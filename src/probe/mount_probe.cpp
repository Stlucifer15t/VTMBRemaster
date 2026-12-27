// Milestone 2 of docs/ANDROID_GLES.md: finds the game folder and lists what it
// mounts. No drawing: this is the VFS half of the port, on the phone's shared
// storage, with the counts the desktop build gives for the same install.
//
// Where the game folder comes from, in order: --game (from the command line on
// a desktop or args.txt), gamedir.txt in one of the folders a phone's file
// manager can write to, OPENBL_GAME_DIR, then a Vampire folder found in one of
// those folders. args.txt has one argument a line (docs/ANDROID_GLES.md §8).
//
// The log is the deliverable: archives with their entry counts and kinds,
// loose files per folder, skipped_packs, native_code, patches applied, the
// same `fs which` answers openbl-cli gives, and how long the mount and one
// map read take on the phone's storage.

#include "openbl/formats/error.hpp"
#include "openbl/formats/vpk.hpp"
#include "openbl/vfs/game_filesystem.hpp"
#include "openbl/vfs/mod_list.hpp"
#include "openbl/vfs/mods.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace openbl::probe {
namespace {

namespace fs = std::filesystem;
using steady = std::chrono::steady_clock;

std::string trim(std::string line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
        line.pop_back();
    }
    std::size_t start = 0;
    while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) {
        ++start;
    }
    return line.substr(start);
}

struct Args {
    std::optional<fs::path> game_dir;
    std::vector<std::string> mods;
    std::optional<fs::path> user_dir;
};

void parse_args(const std::vector<std::string>& argv, Args& out, const char* source) {
    for (std::size_t i = 0; i < argv.size(); ++i) {
        const std::string& a = argv[i];
        const auto next = [&]() -> std::optional<std::string> {
            if (i + 1 >= argv.size()) {
                std::cout << "mount: " << source << ": missing value for " << a << "\n";
                return std::nullopt;
            }
            return argv[++i];
        };
        if (a == "--game") {
            if (auto v = next()) {
                out.game_dir = *v;
            }
        } else if (a == "--mod") {
            if (auto v = next()) {
                out.mods.push_back(*v);
            }
        } else if (a == "--user-dir") {
            if (auto v = next()) {
                out.user_dir = *v;
            }
        } else if (a == "--no-draw") {
            // Accepted for symmetry with the main program's switches; the probe
            // does not draw in this mode anyway.
        } else if (!a.empty()) {
            std::cout << "mount: " << source << ": ignoring argument " << a << "\n";
        }
    }
}

// args.txt from the first folder that has one, one argument a line.
std::vector<std::string> read_args_file(const std::vector<fs::path>& dirs) {
    for (const fs::path& dir : dirs) {
        const fs::path file = dir / "args.txt";
        std::error_code ec;
        if (!fs::is_regular_file(file, ec)) {
            continue;
        }
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            std::cout << "mount: cannot open " << file.string() << "\n";
            continue;
        }
        std::vector<std::string> args;
        std::string line;
        while (std::getline(in, line)) {
            line = trim(std::move(line));
            if (!line.empty()) {
                args.push_back(line);
            }
        }
        std::cout << "mount: args.txt " << file.string() << ": " << args.size() << " argument(s)\n";
        for (const std::string& arg : args) {
            std::cout << "mount:   " << arg << "\n";
        }
        return args;
    }
    return {};
}

// A path from a config file or --game: the install root (the folder holding
// Vampire/), or nothing if no pack000.vpk is there.
std::optional<fs::path> resolve_game_dir(const fs::path& given, const char* source) {
    if (const auto root = vfs::install_root(given)) {
        std::cout << "mount: game folder from " << source << ": " << root->string() << "\n";
        return root;
    }
    std::cout << "mount: " << source << " " << given.string() << ": no pack000.vpk found here or in Vampire/\n";
    return std::nullopt;
}

} // namespace

// Returns true when the mount probe ran (a game folder was found or asked
// for): the caller then does not draw. False: no game folder, run the M1 probe.
bool log_mount_probe(const std::vector<std::string>& argv, const std::vector<fs::path>& config_dirs,
                     const fs::path& default_user_dir) {
    std::cout << "--- mount probe ---\n";
    std::cout << "mount: config folders (args.txt / gamedir.txt):\n";
    for (const fs::path& dir : config_dirs) {
        std::cout << "mount:   " << dir.string() << "\n";
    }

    Args args;
    parse_args(read_args_file(config_dirs), args, "args.txt");
    parse_args(argv, args, "argv");
    const fs::path user_dir = args.user_dir ? *args.user_dir : default_user_dir;

    std::optional<fs::path> game_dir;
    bool asked = false;
    if (args.game_dir) {
        asked = true;
        game_dir = resolve_game_dir(*args.game_dir, "--game");
    }
    if (!game_dir && !asked) {
        for (const fs::path& dir : config_dirs) {
            const fs::path file = dir / "gamedir.txt";
            std::error_code ec;
            if (!fs::is_regular_file(file, ec)) {
                continue;
            }
            std::ifstream in(file, std::ios::binary);
            std::string line;
            if (!std::getline(in, line)) {
                std::cout << "mount: gamedir.txt " << file.string() << " is empty\n";
                continue;
            }
            line = trim(std::move(line));
            std::cout << "mount: gamedir.txt " << file.string() << " says " << line << "\n";
            if (!line.empty()) {
                asked = true;
                game_dir = resolve_game_dir(line, "gamedir.txt");
                if (game_dir) {
                    break;
                }
            }
        }
    }
    if (!game_dir && !asked) {
        if (const char* env = std::getenv("OPENBL_GAME_DIR"); env && *env) {
            game_dir = resolve_game_dir(env, "OPENBL_GAME_DIR");
        }
    }
    if (!game_dir && !asked) {
        for (const fs::path& dir : config_dirs) {
            if (const auto root = vfs::install_root(dir)) {
                game_dir = *root;
                std::cout << "mount: game folder found in " << dir.string() << ": " << root->string() << "\n";
                break;
            }
        }
    }
    if (!game_dir) {
        if (asked) {
            std::cout << "mount: FAILED: no game folder at the path given\n";
            return true; // The user asked to mount; do not fall back to drawing.
        }
        std::cout << "mount: no game folder found (no --game, gamedir.txt or Vampire folder in the folders above)\n";
        return false;
    }

    std::vector<std::string> wanted = args.mods;
    if (wanted.empty()) {
        // A probe convenience: with no --mod, the Unofficial Patch beside the
        // game is mounted if it is there, so the phone test needs only gamedir.txt.
        for (const vfs::ModInfo& mod : vfs::find_mods(*game_dir, user_dir / "mods")) {
            if (mod.id == "unofficial_patch") {
                wanted.push_back(mod.id);
                std::cout << "mount: no --mod given; mounting Unofficial_Patch found at " << mod.dir.string() << "\n";
                break;
            }
        }
    }

    std::vector<std::string> folders;
    try {
        const vfs::ModOrder order = vfs::resolve_mods(*game_dir, user_dir / "mods", wanted);
        for (const std::string& note : order.notes) {
            std::cout << "mount: mods: " << note << "\n";
        }
        for (const vfs::ModInfo& mod : order.mods) {
            folders.push_back(mod.dir.string());
        }
    } catch (const formats::FormatError& e) {
        std::cout << "mount: mods could not be resolved: " << e.what() << "\n";
    }

    const auto mounting = steady::now();
    std::unique_ptr<vfs::GameFileSystem> gfs;
    try {
        gfs = std::make_unique<vfs::GameFileSystem>(*game_dir, folders);
    } catch (const std::exception& e) {
        std::cout << "mount: FAILED: " << e.what() << "\n";
        return true;
    }
    const double mount_ms = std::chrono::duration<double, std::milli>(steady::now() - mounting).count();
    std::cout << "mount: content dir " << gfs->content_dir().string() << "\n";
    std::cout << "mount: mounted in " << std::fixed << std::setprecision(1) << mount_ms << " ms\n" << std::defaultfloat;

    std::cout << "mount: archives " << gfs->archives().size() << "\n";
    for (const auto& archive : gfs->archives()) {
        std::error_code ec;
        const std::uintmax_t size = fs::file_size(archive->file_path(), ec);
        std::cout << "mount:   " << archive->file_path().filename().string() << "  " << archive->entries().size()
                  << " entries"
                  << (archive->kind() == formats::VpkKind::DirectoryIndex ? "  (directory index)" : "");
        if (!ec) {
            std::cout << "  " << size << " bytes";
        }
        std::cout << "\n";
    }

    const auto& game = gfs->game_stats();
    std::cout << "mount: loose files: game " << game.loose_files << " (archives " << game.archives << ", skipped "
              << game.skipped_packs << ")\n";
    for (std::size_t i = 0; i < gfs->mods().size() && i < gfs->mod_stats().size(); ++i) {
        const vfs::ModInfo& mod = gfs->mods()[i];
        const auto& stats = gfs->mod_stats()[i];
        std::cout << "mount: mod: " << mod.id << " name=\"" << mod.name << "\""
                  << (mod.version.empty() ? "" : " version=" + mod.version)
                  << " manifest=" << (mod.manifest ? "yes" : "no") << " dir=" << mod.dir.string() << " loose="
                  << stats.loose_files << " archives=" << stats.archives << "\n";
    }
    std::cout << "mount: played folder " << gfs->played_folder() << "\n";
    const auto all_files = gfs->list_files();
    std::cout << "mount: files " << all_files.size() << " (shadowed " << gfs->shadowed_count() << ")\n";

    std::cout << "mount: skipped_packs " << gfs->skipped_packs().size() << "\n";
    for (const fs::path& file : gfs->skipped_packs()) {
        std::cout << "mount:   not mounted (a pack number before it is missing): " << file.string() << "\n";
    }
    std::cout << "mount: native_code " << gfs->native_code().size() << "\n";
    for (const fs::path& file : gfs->native_code()) {
        std::cout << "mount:   not run (32-bit code for the original's program): " << file.string() << "\n";
    }

    const auto patched_files = gfs->patched_files();
    const auto patched_maps = gfs->patched_maps();
    std::cout << "mount: patches applied: " << patched_files.size() << " files, " << patched_maps.size() << " maps\n";
    std::cout << "mount: patch problems " << gfs->patch_problems().size() << ", conflicts "
              << gfs->patch_conflicts().size() << "\n";
    for (const auto& p : gfs->patch_problems()) {
        std::cout << "mount:   patch problem: " << gfs->mods()[p.mod].id << "'s patch of " << p.path << ": "
                  << p.message << "\n";
    }
    for (const auto& c : gfs->patch_conflicts()) {
        std::cout << "mount:   patch conflict: " << c.path
                  << (c.entry.empty() ? "" : " (" + c.entry + ")") << ": " << gfs->mods()[c.winner].id << " over "
                  << gfs->mods()[c.loser].id << "\n";
    }

    // The same answers `openbl-cli fs which` gives, for files the patch brings.
    for (const char* path : {"maps/sp_tutorial_1.bsp", "python/vamputil.py"}) {
        const auto source = gfs->source_of(path);
        if (!source) {
            std::cout << "mount: which " << path << ": not found\n";
        } else {
            std::cout << "mount: which " << path << ": "
                      << (source->kind == vfs::GameFileSystem::Source::Kind::Loose ? "loose   " : "archive ")
                      << source->file.string() << "\n";
        }
    }

    // One map read: the storage performance number later milestones depend on.
    std::string map = "maps/sp_tutorial_1.bsp";
    if (!gfs->source_of(map)) {
        map.clear();
        for (const std::string& path : all_files) {
            if (path.starts_with("maps/") && path.ends_with(".bsp")) {
                map = path;
                std::cout << "mount: maps/sp_tutorial_1.bsp is not there; timing " << map << " instead\n";
                break;
            }
        }
    }
    if (!map.empty()) {
        vfs::GameFileSystem::MapPatchNotes notes;
        const auto reading = steady::now();
        const auto data = gfs->read_map(map, notes);
        const double read_ms = std::chrono::duration<double, std::milli>(steady::now() - reading).count();
        if (data) {
            std::cout << "mount: read " << map << ": " << data->size() << " bytes in " << std::fixed
                      << std::setprecision(1) << read_ms << " ms\n" << std::defaultfloat;
        } else {
            std::cout << "mount: read " << map << ": FAILED in " << std::fixed << std::setprecision(1) << read_ms
                      << " ms\n" << std::defaultfloat;
        }
        for (const auto& p : notes.problems) {
            std::cout << "mount:   map patch problem: " << p.path << ": " << p.message << "\n";
        }
        for (const auto& c : notes.conflicts) {
            std::cout << "mount:   map patch conflict: " << c.path << "\n";
        }
    } else {
        std::cout << "mount: no .bsp map found to time\n";
    }
    if (const auto script = gfs->read("python/vamputil.py")) {
        std::cout << "mount: read python/vamputil.py: " << script->size() << " bytes\n";
    }
    std::cout << "--- end of the mount probe ---\n";
    return true;
}

} // namespace openbl::probe
