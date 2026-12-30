#include "openbl/platform/desktop.hpp"

#include "openbl/platform/window.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_system.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <chrono>
#include <mutex>
#include <optional>
#include <streambuf>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif
#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace openbl::platform {

namespace {

#ifdef _WIN32
std::optional<std::filesystem::path> registry_path(HKEY root, const wchar_t* key, const wchar_t* value) {
    // Steam's and GOG's keys are in either view of the registry.
    for (const DWORD view : {RRF_SUBKEY_WOW6464KEY, RRF_SUBKEY_WOW6432KEY}) {
        wchar_t text[1024];
        DWORD bytes = sizeof(text);
        if (RegGetValueW(root, key, value, RRF_RT_REG_SZ | view, nullptr, text, &bytes) == ERROR_SUCCESS && text[0]) {
            return std::filesystem::path(text);
        }
    }
    return std::nullopt;
}
#endif

} // namespace

std::vector<InstallCandidate> game_install_candidates() {
    std::vector<InstallCandidate> out;
    if (const char* base = SDL_GetBasePath()) {
        // (It ends in a separator, so its parent is the folder itself.)
        const std::filesystem::path own = std::filesystem::path(reinterpret_cast<const char8_t*>(base)).parent_path();
        out.push_back({"", own});
        out.push_back({"", own.parent_path()});
    }
    const std::filesystem::path steam_folder = std::filesystem::path("steamapps") / "common" / "Vampire The Masquerade - Bloodlines";
#ifdef _WIN32
    if (const auto dir = registry_path(HKEY_LOCAL_MACHINE,
                                       L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 2600",
                                       L"InstallLocation")) {
        out.push_back({"Steam", *dir});
    }
    if (const auto steam = registry_path(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath")) {
        out.push_back({"Steam", *steam / steam_folder});
    }
    if (const auto dir = registry_path(HKEY_LOCAL_MACHINE, L"SOFTWARE\\GOG.com\\Games\\1207659240", L"path")) {
        out.push_back({"GOG", *dir});
    }
#else
    if (const char* home = std::getenv("HOME")) {
        out.push_back({"Steam", std::filesystem::path(home) / ".steam" / "steam" / steam_folder});
        out.push_back({"Steam", std::filesystem::path(home) / ".local" / "share" / "Steam" / steam_folder});
    }
#endif
    return out;
}

bool log_without_terminal([[maybe_unused]] const std::filesystem::path& log) {
#ifdef _WIN32
    DWORD processes[2];
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    const DWORD type = out && out != INVALID_HANDLE_VALUE ? GetFileType(out) : FILE_TYPE_UNKNOWN;
    if (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE) {
        return false;
    }
    if (GetConsoleWindow() && GetConsoleProcessList(processes, 2) != 1) {
        return false; // A terminal's.
    }
    FreeConsole();
    std::error_code ec;
    std::filesystem::create_directories(log.parent_path(), ec);
    FILE* file = nullptr;
    if (_wfreopen_s(&file, log.c_str(), L"w", stdout) != 0) {
        return false;
    }
    // Errors are written once, as the program ends: after the rest.
    if (_wfreopen_s(&file, log.c_str(), L"a", stderr) != 0) {
        return true;
    }
    return true;
#else
#if defined(__ANDROID__)
    // Android has no terminal: every line of stdout/stderr goes to the log
    // file (external app folder first, so a file manager can reach it without
    // adb), and to logcat under the app's tag. The tee lives until the
    // process ends.
    class AndroidTee final : public std::streambuf {
    public:
        AndroidTee() {
            std::error_code ec;
            if (const char* ext = SDL_GetAndroidExternalStoragePath()) {
                std::filesystem::create_directories(ext, ec);
                add(std::filesystem::path(ext) / "log.txt");
            }
            if (const char* in = SDL_GetAndroidInternalStoragePath()) {
                std::filesystem::create_directories(in, ec);
                add(std::filesystem::path(in) / "log.txt");
            }
            // A file manager cannot reach Android/data on Android 11+: keep a
            // copy in Download, where the user can pick it up.
            std::filesystem::create_directories("/storage/emulated/0/Download/VTMBRemastered", ec);
            add("/storage/emulated/0/Download/VTMBRemastered/log.txt");
        }
        void add(const std::filesystem::path& file) {
            auto stream = std::make_unique<std::ofstream>(file, std::ios::app);
            if (!stream->is_open()) {
                return;
            }
            files_.push_back(std::move(stream));
            sinks_.push_back(files_.back()->rdbuf());
        }
        void set_forward(std::streambuf* out) { out_ = out; }

    protected:
        int overflow(int c) override {
            if (c == EOF) {
                return 0;
            }
            if (c == '\n') {
                emit();
            } else {
                line_.push_back(static_cast<char>(c));
            }
            return c;
        }
        int sync() override {
            if (!line_.empty()) {
                emit();
            }
            // Explicit flushes (not ordinary newlines) must reach disk. In
            // particular, preserve the final startup error before a modal
            // error box or process exit rather than leaving a partial log.
            const std::lock_guard lock(mutex_);
            flush();
            return 0;
        }

    private:
        void emit() {
            // The audio device's callback logs from SDL's own thread (and the
            // job pool's workers can too), so lines are assembled one at a
            // time. No flush per line: the Download copy lives on FUSE, where
            // every flushed write is a round-trip through the FUSE daemon,
            // and the game logs tens of lines a frame (the phone's seventh
            // run: ~1.2-2 s a frame, much of it here). The file buffers batch
            // the lines, and everything is flushed every so often instead.
            const std::lock_guard lock(mutex_);
            for (std::streambuf* sink : sinks_) {
                sink->sputn(line_.data(), static_cast<std::streamsize>(line_.size()));
                sink->sputc('\n');
            }
            __android_log_print(ANDROID_LOG_INFO, "VTMBRemastered", "%s", line_.c_str());
            if (out_) {
                out_->sputn(line_.data(), static_cast<std::streamsize>(line_.size()));
                out_->sputc('\n');
            }
            line_.clear();
            const auto now = std::chrono::steady_clock::now();
            if (++lines_since_flush_ >= 64 || now - last_flush_ > std::chrono::seconds(2)) {
                flush();
                last_flush_ = now;
            }
        }
        // Pushes the buffered lines to the files (not per line: per batch).
        void flush() {
            for (std::streambuf* sink : sinks_) {
                sink->pubsync();
            }
            if (out_) {
                out_->pubsync();
            }
            lines_since_flush_ = 0;
        }

        std::streambuf* out_ = nullptr;
        std::vector<std::unique_ptr<std::ofstream>> files_;
        std::vector<std::streambuf*> sinks_;
        std::string line_;
        std::mutex mutex_;
        int lines_since_flush_ = 0;
        std::chrono::steady_clock::time_point last_flush_ = std::chrono::steady_clock::now();
    };
    (void)log;
    auto* tee = new AndroidTee();
    tee->set_forward(std::cout.rdbuf());
    std::cout.rdbuf(tee);
    std::cerr.rdbuf(tee);
    std::cout << "log: Android logging to log.txt and logcat\n";
    return true;
#else
    (void)log;
    return false;
#endif
#endif
}

void show_error(const std::string& title, const std::string& text) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), text.c_str(), nullptr);
}

std::optional<std::size_t> ask(const std::string& title, const std::string& text, const std::vector<std::string>& buttons) {
    std::vector<SDL_MessageBoxButtonData> data;
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        const SDL_MessageBoxButtonFlags flags = (i == 0 ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0u) |
                                                (i + 1 == buttons.size() ? SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT : 0u);
        data.push_back({flags, static_cast<int>(i), buttons[i].c_str()});
    }
    SDL_MessageBoxData box{};
    box.flags = SDL_MESSAGEBOX_INFORMATION | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT;
    box.title = title.c_str();
    box.message = text.c_str();
    box.numbuttons = static_cast<int>(data.size());
    box.buttons = data.data();
    int clicked = -1;
    if (!SDL_ShowMessageBox(&box, &clicked) || clicked < 0) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(clicked);
}

namespace {

// Asks for one path; `filter`: the files shown, null for folders.
std::optional<std::filesystem::path> pick(SDL_FileDialogType type, const std::string& title, const std::filesystem::path& start,
                                          const SDL_DialogFileFilter* filter, const Window* window) {
    // The answer comes from the picker's own thread.
    struct Answer {
        std::optional<std::filesystem::path> dir;
        std::atomic<bool> done{false};
    } answer;
    const auto chosen = [](void* to, const char* const* files, int) {
        auto& a = *static_cast<Answer*>(to);
        if (files && files[0]) {
            a.dir = std::filesystem::path(reinterpret_cast<const char8_t*>(files[0]));
        } else if (!files) {
            std::fprintf(stderr, "the file picker: %s\n", SDL_GetError());
        }
        a.done.store(true, std::memory_order_release);
    };
    const std::u8string at = start.u8string();
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title.c_str());
    if (!at.empty()) {
        SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, reinterpret_cast<const char*>(at.c_str()));
    }
    if (window) {
        SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, window->handle());
    }
    if (filter) {
        SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, const_cast<SDL_DialogFileFilter*>(filter));
        SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 1);
    }
    SDL_ShowFileDialogWithProperties(type, chosen, &answer, props);
    while (!answer.done.load(std::memory_order_acquire)) {
        SDL_PumpEvents(); // The window behind it keeps answering the system.
        SDL_Delay(10);
    }
    SDL_DestroyProperties(props);
    return answer.dir;
}

} // namespace

std::optional<std::filesystem::path> pick_folder(const std::string& title, const std::filesystem::path& start,
                                                 const Window* window) {
    return pick(SDL_FILEDIALOG_OPENFOLDER, title, start, nullptr, window);
}

std::optional<std::filesystem::path> pick_file(const std::string& title, const std::string& kind, const std::string& endings,
                                               const Window* window) {
    const SDL_DialogFileFilter filter{kind.c_str(), endings.c_str()};
    return pick(SDL_FILEDIALOG_OPENFILE, title, {}, &filter, window);
}

namespace {

std::string utf8(const std::filesystem::path& p) {
    const std::u8string s = p.u8string();
    return {s.begin(), s.end()};
}

} // namespace

bool start_program(const std::filesystem::path& program, const std::vector<std::string>& arguments) {
    const std::string name = utf8(program);
    std::vector<const char*> args{name.c_str()};
    for (const std::string& a : arguments) {
        args.push_back(a.c_str());
    }
    args.push_back(nullptr);
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args.data());
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!process) {
        std::fprintf(stderr, "%s: %s\n", name.c_str(), SDL_GetError());
        return false;
    }
    SDL_DestroyProcess(process); // The handle; the program runs on.
    return true;
}

std::filesystem::path program_dir() {
    const char* base = SDL_GetBasePath();
    return base ? std::filesystem::path(reinterpret_cast<const char8_t*>(base)) : std::filesystem::path();
}

void show_folder(const std::filesystem::path& dir) {
    const std::u8string path = dir.generic_u8string();
    SDL_OpenURL(("file:///" + std::string(path.begin(), path.end())).c_str());
}

} // namespace openbl::platform
