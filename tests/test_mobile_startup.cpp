#include "../src/app/mobile_startup.hpp"
#include "openbl/formats/error.hpp"
#include "openbl/formats/vpk.hpp"
#include "openbl/vfs/game_filesystem.hpp"
#include "openbl/vfs/mods.hpp"
#include "test_support.hpp"
#include <doctest/doctest.h>

using namespace openbl;
using namespace openbl::test;

TEST_CASE("Mobile startup: selected folder overrides all file paths without dropping launch options") {
    TempDir tmp;
    const auto selected = tmp.path() / "My games" / "Any name";
    std::filesystem::create_directories(selected / "Vampire");
    formats::write_vpk(selected / "Vampire" / "pack000.vpk", {});
    const std::vector<std::string> args{"--game", "/old/location", "--mod", "unofficial_patch", "--size", "1200x540",
                                         "--game", "/another/old/location", "--no-vsync"};
    const auto merged = app::mobile_startup_arguments(args, selected);
    CHECK(merged == std::vector<std::string>{"--mod", "unofficial_patch", "--size", "1200x540", "--no-vsync",
                                            "--game", selected.string()});
    CHECK(app::mobile_startup_arguments(args, selected / "Vampire") == merged);
    CHECK(app::mobile_startup_arguments(args, std::nullopt) == args);
    CHECK(app::mobile_startup_arguments(args, tmp.path() / "not-a-game") == args);
}

TEST_CASE("Mobile startup: a valid older install must not override the latest picker selection") {
    TempDir tmp;
    const auto first = tmp.path() / "First install", picked = tmp.path() / "Picked install";
    for (const auto& root : {first, picked}) {
        std::filesystem::create_directories(root / "Vampire");
        formats::write_vpk(root / "Vampire" / "pack000.vpk", {});
    }
    CHECK(app::mobile_startup_arguments({"--game", first.string()}, picked) ==
          std::vector<std::string>{"--game", picked.string()});
}

TEST_CASE("Mobile startup: patch resolves at any relocated selected install without a hardcoded path") {
    TempDir tmp;
    auto selected = tmp.path() / "Storage card" / "Bloodlines copy";
    std::filesystem::create_directories(selected / "Vampire");
    formats::write_vpk(selected / "Vampire" / "pack000.vpk", {});
    write_raw(selected / "Unofficial_Patch" / "python" / "vamputil.py", bytes("patch marker"));
    const auto moved = tmp.path() / "Elsewhere" / "Renamed install";
    std::filesystem::create_directories(moved.parent_path());
    std::filesystem::rename(selected, moved);
    const auto args = app::mobile_startup_arguments({"--game", selected.string(), "--mod", "unofficial_patch"}, moved);
    REQUIRE(args.size() == 4);
    CHECK(args[3] == moved.string());
    const auto order = vfs::resolve_mods(moved, {}, {args[1]});
    REQUIRE(order.mods.size() == 1);
    CHECK(order.mods[0].dir == moved / "Unofficial_Patch");
    const vfs::GameFileSystem fs(moved, {order.mods[0].dir.string()});
    CHECK(fs.read("python/vamputil.py") == bytes("patch marker"));
    // An explicitly enabled but genuinely missing mod still reports the error.
    CHECK_THROWS_AS(vfs::resolve_mods(moved, {}, {"missing_patch"}), formats::FormatError);
}
