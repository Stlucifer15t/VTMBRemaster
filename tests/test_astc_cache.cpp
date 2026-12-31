#include "openbl/render/astc_cache.hpp"
#include <doctest/doctest.h>
#include <array>
#include <thread>

using openbl::render::AstcCache;
namespace fs = std::filesystem;

TEST_CASE("ASTC cache: persistent, bounded, content keyed and safe on failed storage") {
    const auto dir = fs::temp_directory_path() / ("vtmb-cache-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    REQUIRE(fs::create_directory(dir));
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ec; fs::remove_all(root, ec); }
    } cleanup{dir};
    AstcCache cache;
    const AstcCache::Blocks input{{1,2,3,4}, {5,6}};
    const std::array<std::size_t, 2> sizes{4,2};
    AstcCache::Blocks output;
    auto source = input.front();
    const auto key = AstcCache::hash(std::as_bytes(std::span(source)));
    cache.configure(dir, 64);
    cache.write(key, input);
    {
        AstcCache reopened;
        reopened.configure(dir, 64);
        REQUIRE(reopened.read(key, sizes, output));
        CHECK(output == input);
    }
    source[1]++;
    CHECK_FALSE(cache.read(AstcCache::hash(std::as_bytes(std::span(source))), sizes, output));
    const auto path = fs::directory_iterator(dir)->path();
    std::fstream(path, std::ios::binary | std::ios::in | std::ios::out).seekp(16).put('x');
    CHECK_FALSE(cache.read(key, sizes, output));
    fs::resize_file(path, 2);
    CHECK_FALSE(cache.read(key, sizes, output));
    cache.write(key, input);
    REQUIRE(cache.read(key, sizes, output));
    const auto writer = [&] { for (int i = 0; i < 8; ++i) cache.write(7, input); };
    std::thread worker(writer);
    writer();
    worker.join();
    REQUIRE(cache.read(7, sizes, output));
    CHECK(output == input);
    cache.write(8, input);
    std::uintmax_t bytes = 0;
    for (const auto& entry : fs::directory_iterator(dir)) bytes += entry.file_size();
    CHECK(bytes <= 64);
    std::ofstream(dir / "keep.txt") << "unrelated";
    cache.configure(dir, 64, true);
    CHECK_FALSE(cache.read(8, sizes, output));
    CHECK(fs::exists(dir / "keep.txt"));
    // Three 22-byte items fit; the fourth evicts one. Give the entries
    // deterministic ages so this works on coarse timestamp filesystems.
    cache.configure(dir, 80);
    for (int i = 1; i <= 3; ++i) {
        cache.write(i, input);
        fs::last_write_time(dir / ("v1-" + std::to_string(i) + ".astc"),
                            fs::file_time_type::clock::now() - std::chrono::hours(4 - i));
    }
    REQUIRE(cache.read(1, sizes, output));
    cache.write(4, input);
    CHECK(cache.read(1, sizes, output));
    CHECK_FALSE(cache.read(2, sizes, output));
    CHECK(cache.read(3, sizes, output));
    CHECK(cache.read(4, sizes, output));
    cache.configure(dir / "keep.txt" / "cache", 64);
    CHECK_FALSE(cache.enabled());
    cache.write(key, input);
    CHECK_FALSE(cache.read(key, sizes, output));
    CHECK(cache.take_stats().errors > 0);
}
