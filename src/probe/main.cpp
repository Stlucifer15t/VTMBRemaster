// The Android bring-up probe: Milestone 1 of docs/ANDROID_GLES.md.
//
// It is a program of its own rather than `VTMBRemastered` with the renderer off,
// because Milestone 1 has one job: answer, from a phone log, the questions that
// decide the rest of the port (§10). It therefore links only the layers it needs
// to ask them — core, formats (for the PNG), platform (window, input, paths) and
// the GLES backend — and not the game, the renderer, the shader step or the
// script host, all of which are later milestones.
//
// What it does, in order, logging each step and each failure:
//
//   1. redirects the log to files the user can reach without a PC (§7),
//   2. says what device and what SDL this is,
//   3. makes a window and a GLES 3.0 context; the backend logs the driver's
//      strings, limits and extensions as it comes up (§6),
//   4. clears and presents frames, so that "it draws" is a colour on the screen
//      and a frame time in the log,
//   5. reads one frame back and writes it as a PNG, to prove the screenshot
//      path Milestone 3 depends on (§3),
//   6. probes the Vulkan driver, which may make the GLES backend unnecessary (§1.1),
//   7. probes the file system, which decides how the game folder is reached (§7).

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_system.h>

#include "openbl/formats/image_write.hpp"
#include "openbl/platform/window.hpp"
#include "openbl/rhi/opengl.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#if defined(__ANDROID__)
#include <android/log.h>
#include <sys/system_properties.h>
#endif

namespace openbl::probe {

// Defined in vulkan_probe.cpp; does nothing when Vulkan headers were not there.
void log_vulkan_support(const std::string& driver_path);

// Defined in mount_probe.cpp (Milestone 2): true when a game folder was found
// or asked for, so the probe does not draw.
bool log_mount_probe(const std::vector<std::string>& argv, const std::vector<std::filesystem::path>& config_dirs,
                     const std::filesystem::path& default_user_dir);

namespace {

using steady = std::chrono::steady_clock; // (Not `clock`: time.h names a function that.)

constexpr const char* kTag = "VTMBProbe";
constexpr int kMaxFrames = 600;
constexpr double kRunSeconds = 8.0;

// Everything the program prints goes to stdout, which is what
// platform::log_without_terminal redirects into a log file on a machine with no
// terminal. Here the same lines go to the log files this owns, to logcat, and to
// the terminal when there is one, so the one log answers the milestone whether the
// program ran to the end or not.
//
// The tee owns the files: a sink that was destroyed while still registered would
// be written to by the lines printed after it (the failure line, especially),
// which is the first crash this program had.
class TeeBuffer final : public std::streambuf {
public:
    explicit TeeBuffer(std::streambuf* out) : out_(out) {}

    // Opens `file` for appending and writes every line to it. False if it could
    // not be opened, with the reason in the log.
    bool open(const std::filesystem::path& file) {
        std::unique_ptr<std::ofstream> stream = std::make_unique<std::ofstream>(file, std::ios::app);
        if (!stream->is_open()) {
            std::cout << "probe: could not open " << file.string() << "\n";
            return false;
        }
        std::cout << "probe: logging to " << file.string() << "\n";
        files_.push_back(std::move(stream));
        sinks_.push_back(files_.back()->rdbuf());
        return true;
    }

    std::size_t open_count() const { return files_.size(); }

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
        return 0;
    }

private:
    void emit() {
        if (out_) {
            out_->sputn(line_.data(), static_cast<std::streamsize>(line_.size()));
            out_->sputc('\n');
            out_->pubsync(); // Else a crash loses what was printed but not flushed.
        }
        for (std::streambuf* sink : sinks_) {
            sink->sputn(line_.data(), static_cast<std::streamsize>(line_.size()));
            sink->sputc('\n');
            sink->pubsync(); // So a log survives the app being killed.
        }
#if defined(__ANDROID__)
        __android_log_print(ANDROID_LOG_INFO, kTag, "%s", line_.c_str());
#endif
        line_.clear();
    }

    std::streambuf* out_ = nullptr;
    std::vector<std::unique_ptr<std::ofstream>> files_;
    std::vector<std::streambuf*> sinks_;
    std::string line_;
};

TeeBuffer* tee = nullptr;

// Where the log and the screenshot go. Android keeps an app's own files in two
// places; the Download folder is the one a phone's file manager shows without a
// permission, and it is what the user chose (all-files access, §7), so all three
// are tried and the log says which worked.
std::vector<std::filesystem::path> output_dirs() {
    std::vector<std::filesystem::path> dirs;
#if defined(__ANDROID__)
    const auto push = [&dirs](const char* path, const char* what) {
        if (!path) {
            return;
        }
        std::filesystem::path dir = std::filesystem::path(path) / kTag;
        std::cout << "probe: " << what << " -> " << dir.string() << "\n";
        dirs.push_back(dir);
    };
    push(SDL_GetAndroidExternalStoragePath(), "external storage");
    push(SDL_GetAndroidInternalStoragePath(), "internal storage");
    dirs.push_back(std::filesystem::path("/storage/emulated/0/Download") / kTag);
#else
    char* pref = SDL_GetPrefPath("OpenBL", "VTMBProbe");
    if (pref) {
        dirs.push_back(pref);
        SDL_free(pref);
    }
    dirs.push_back(std::filesystem::current_path() / "VTMBProbe");
#endif
    return dirs;
}

// The screenshot, written where the log went. A PNG is the one file the user can
// look at directly, and the path is what Milestone 3's parity check needs (§9).
void write_outputs(const std::vector<std::filesystem::path>& dirs, std::uint32_t width, std::uint32_t height,
                   const std::vector<std::uint8_t>& rgba) {
    for (const std::filesystem::path& dir : dirs) {
        const std::filesystem::path png = dir / "probe.png";
        try {
            formats::write_png(png, rgba, width, height);
            std::cout << "probe: wrote " << png.string() << "\n";
        } catch (const std::exception& e) {
            std::cout << "probe: could not write " << png.string() << ": " << e.what() << "\n";
        }
    }
}

// Where a phone's file manager can leave args.txt or gamedir.txt, first wins.
// The internal pref folder is not reachable without adb; the app's external
// files folder, Download/VTMBProbe (where the log goes) and Download are.
std::vector<std::filesystem::path> user_file_dirs() {
    std::vector<std::filesystem::path> dirs;
    dirs.push_back(platform::user_data_dir());
#if defined(__ANDROID__)
    if (const char* ext = SDL_GetAndroidExternalStoragePath()) {
        dirs.emplace_back(ext);
    }
    dirs.emplace_back("/storage/emulated/0/Download/VTMBProbe");
    dirs.emplace_back("/storage/emulated/0/Download");
    dirs.emplace_back("/storage/emulated/0");
#else
    dirs.push_back(std::filesystem::current_path());
#endif
    return dirs;
}

void log_device() {
    std::cout << "probe: SDL " << SDL_GetVersion() << " on " << SDL_GetPlatform() << "\n";
    std::cout << "probe: cpu cores " << SDL_GetNumLogicalCPUCores() << ", ram " << SDL_GetSystemRAM() << " MB\n";
#if defined(__ANDROID__)
    char value[92] = {};
    const char* props[] = {"ro.product.model", "ro.product.manufacturer", "ro.board.platform", "ro.build.version.release",
                           "ro.build.version.sdk", "ro.hardware", "dalvik.vm.heapsize"};
    for (const char* name : props) {
        value[0] = '\0';
        if (__system_property_get(name, value) > 0) {
            std::cout << "probe: " << name << " = " << value << "\n";
        }
    }
    std::cout << "probe: Android API " << SDL_GetAndroidSDKVersion() << "\n";
#endif
}

// After the window exists, so SDL has brought the video driver and display up.
void log_display() {
    std::cout << "probe: video driver: "
              << (SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "(none)") << "\n";
    const SDL_DisplayID display = SDL_GetPrimaryDisplay();
    const SDL_DisplayMode* mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
    if (mode) {
        std::cout << "probe: display " << SDL_GetDisplayName(display) << " " << mode->w << "x" << mode->h << " at "
                  << mode->refresh_rate << " Hz, density " << SDL_GetDisplayContentScale(display) << "\n";
    } else {
        std::cout << "probe: no display mode reported\n";
    }
}

// §7: what the program can actually see of the file system. The counts are what
// Milestone 2 will have to walk, so they are worth timing.
void log_storage() {
    std::vector<std::filesystem::path> roots;
#if defined(__ANDROID__)
    if (const char* ext = SDL_GetAndroidExternalStoragePath()) {
        roots.push_back(ext);
    }
    if (const char* in = SDL_GetAndroidInternalStoragePath()) {
        roots.push_back(in);
    }
    roots.push_back("/storage/emulated/0");
    roots.push_back("/sdcard");
    roots.push_back("/storage/emulated/0/Android/data");
#else
    roots.push_back(std::filesystem::current_path());
#endif
    for (const std::filesystem::path& root : roots) {
        std::error_code ec;
        if (!std::filesystem::exists(root, ec)) {
            std::cout << "probe: fs " << root.string() << ": missing" << (ec ? " (" + ec.message() + ")" : "") << "\n";
            continue;
        }
        std::size_t entries = 0;
        std::size_t dirs = 0;
        bool game = false;
        bool readable = true;
        std::filesystem::directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec);
        const std::filesystem::directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            if (ec) {
                readable = false;
                break;
            }
            ++entries;
            if (it->is_directory(ec)) {
                ++dirs;
                if (ec) {
                    ec.clear();
                }
            }
            const std::string name = it->path().filename().string();
            if (name == "Vampire" || name == "Unofficial_Patch") {
                game = true;
            }
            if (entries >= 4096) {
                break; // A probe, not a scan.
            }
        }
        std::cout << "probe: fs " << root.string() << ": " << (readable ? std::to_string(entries) + " entries, "
                                                                         + std::to_string(dirs) + " of them folders"
                                                                  : "NOT READABLE")
                  << (ec ? ", " + ec.message() : "") << (game ? ", holds a game folder" : "") << "\n";
    }
    // The path the game folder will be given by (gamedir.txt, mod_list.cpp).
    char* pref = SDL_GetPrefPath("OpenBL", "OpenBL");
    if (pref) {
        std::filesystem::path gamedir = std::filesystem::path(pref) / "gamedir.txt";
        std::ifstream in{gamedir};
        std::string line;
        if (in && std::getline(in, line)) {
            std::cout << "probe: gamedir.txt says " << line << "\n";
        } else {
            std::cout << "probe: no gamedir.txt yet at " << gamedir.string() << "\n";
        }
        SDL_free(pref);
    }
}

std::string hex4(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    char text[32];
    std::snprintf(text, sizeof text, "%u %u %u %u", r, g, b, a);
    return text;
}

int run(int argc, char* argv[]) {
    const auto started = steady::now();
    tee = new TeeBuffer(std::cout.rdbuf());
    std::cout.rdbuf(tee);
    std::cout << "\n=== VTMBProbe " << __DATE__ << " " << __TIME__ << " ===\n";
    const std::vector<std::filesystem::path> dirs = output_dirs();
    for (const std::filesystem::path& dir : dirs) {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (ec) {
            std::cout << "probe: could not make " << dir.string() << ": " << ec.message() << "\n";
            continue;
        }
        tee->open(dir / "log.txt");
    }
    std::cout << "probe: " << tee->open_count() << " log file(s) open\n";

    // The back gesture quits the program instead of only hiding it, so that the
    // log is closed and the frame loop ends (docs/ANDROID_GLES.md §8's input row).
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    // Do not stop the native thread when the activity pauses: the probe must
    // finish and write its log even if the screen turns off.
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");

    log_device();

    // Milestone 2 (docs/ANDROID_GLES.md §9): a game folder found through
    // --game, args.txt or gamedir.txt mounts the VFS and logs what it mounts,
    // with no window and no drawing.
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    const std::filesystem::path user_dir = platform::user_data_dir();
    if (log_mount_probe(args, user_file_dirs(), user_dir)) {
        std::cout << "probe: OK\n";
        std::cout.flush();
        return 0;
    }

    platform::WindowDesc desc;
    desc.title = "VTMBProbe";
    desc.width = 1280;
    desc.height = 720;
    desc.api = platform::GraphicsApi::OpenGLES;
    // After the window, because the display and the video driver are only known
    // once SDL has been brought up (asking before it crashed the first run).
    platform::Window window(desc);
    log_display();
    std::cout << "probe: window " << window.framebuffer_size().first << "x" << window.framebuffer_size().second
              << " pixels\n";

    rhi::GlesOptions options;
    options.vsync = true;
    std::unique_ptr<rhi::Device> device = rhi::create_gles_device(window, options);
    const rhi::DeviceInfo info = device->info();
    std::cout << "renderer: " << info.backend << " on " << info.adapter << "\n";

    // Frames, so that there is a picture and a timing. The clear colour is the
    // one FrameDesc carries, so this is the colour a first map would show.
    const rhi::FrameDesc frame;
    std::uint64_t presented = 0;
    std::uint64_t skipped = 0;
    bool keep = true;
    while (keep && presented < static_cast<std::uint64_t>(kMaxFrames)) {
        const double elapsed = std::chrono::duration<double>(steady::now() - started).count();
        if (elapsed > kRunSeconds) {
            break;
        }
        keep = window.poll_events();
        rhi::CommandList* list = device->begin_frame(frame);
        if (!list) {
            ++skipped;
            platform::wait_precisely(0.05);
            continue;
        }
        device->end_frame();
        ++presented;
    }
    const double ms = std::chrono::duration<double, std::milli>(steady::now() - started).count();
    std::cout << "probe: cleared " << presented << " frames in " << ms << " ms"
              << (presented ? ", " + std::to_string(ms / static_cast<double>(presented)) + " ms a frame" : "")
              << (skipped ? ", " + std::to_string(skipped) + " frames skipped with no surface" : "") << "\n";

    // The screenshot path: request it, draw the frame it reads, take it.
    device->request_capture();
    if (rhi::CommandList* list = device->begin_frame(frame)) {
        device->end_frame();
        (void)list;
    }
    if (std::optional<rhi::CapturedImage> image = device->take_capture()) {
        std::cout << "probe: read back " << image->width << "x" << image->height << " of " << image->rgba.size()
                  << " bytes\n";
        if (image->rgba.size() >= 4 && image->width > 2 && image->height > 2) {
            const std::size_t centre = (static_cast<std::size_t>(image->height) / 2 * image->width +
                                        static_cast<std::size_t>(image->width) / 2) * 4;
            const auto* px = image->rgba.data();
            std::cout << "probe: centre pixel " << hex4(px[centre], px[centre + 1], px[centre + 2], px[centre + 3])
                      << ", the clear colour wants about "
                      << hex4(static_cast<std::uint8_t>(frame.clear_color[0] * 255.0f + 0.5f),
                              static_cast<std::uint8_t>(frame.clear_color[1] * 255.0f + 0.5f),
                              static_cast<std::uint8_t>(frame.clear_color[2] * 255.0f + 0.5f),
                              static_cast<std::uint8_t>(frame.clear_color[3] * 255.0f + 0.5f))
                      << "\n";
            write_outputs(dirs, image->width, image->height, image->rgba);
        }
    } else {
        std::cout << "probe: no frame came back from take_capture()\n";
    }

    // An imported Vulkan driver named in the user folder (docs/ANDROID_GLES.md §1.2).
    std::string vulkan_driver;
    if (char* pref = SDL_GetPrefPath("OpenBL", "OpenBL")) {
        std::ifstream in(std::filesystem::path(pref) / "vulkan_driver.txt");
        if (in && std::getline(in, vulkan_driver)) {
            while (!vulkan_driver.empty() &&
                   (vulkan_driver.back() == '\r' || vulkan_driver.back() == ' ' || vulkan_driver.back() == '\t')) {
                vulkan_driver.pop_back();
            }
            std::cout << "probe: vulkan_driver.txt says " << vulkan_driver << "\n";
        }
        SDL_free(pref);
    }
    log_vulkan_support(vulkan_driver);
    log_storage();

    // Let the user see the colour before the window goes: a phone screen is the
    // other half of this milestone's evidence.
    std::cout << "probe: done, holding the screen for 5 s\n";
    const auto until = steady::now() + std::chrono::seconds(5);
    while (steady::now() < until && window.poll_events()) {
        if (rhi::CommandList* list = device->begin_frame(frame)) {
            device->end_frame();
            (void)list;
        } else {
            platform::wait_precisely(0.05);
        }
    }
    device->wait_idle();
    std::cout << "probe: OK\n";
    std::cout.flush();
    return 0;
}

} // namespace
} // namespace openbl::probe

int main(int argc, char* argv[]) {
    int code = 0;
    try {
        code = openbl::probe::run(argc, argv);
    } catch (const std::exception& e) {
        std::cout << "probe: FAILED: " << e.what() << "\n";
#if defined(__ANDROID__)
        __android_log_print(ANDROID_LOG_ERROR, openbl::probe::kTag, "FAILED: %s", e.what());
#endif
        code = 1;
    } catch (...) {
        std::cout << "probe: FAILED: an exception that is not std::exception\n";
        code = 1;
    }
    std::cout.flush();
    return code;
}
