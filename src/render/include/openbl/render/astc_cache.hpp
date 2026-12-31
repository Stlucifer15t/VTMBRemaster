#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace openbl::render {

// Private, disposable data. Bump the prefix when the encoder profile or layout changes.
class AstcCache {
public:
    using Blocks = std::vector<std::vector<std::uint8_t>>;
    struct Stats {
        std::uint64_t hits = 0, misses = 0, bytes = 0, writes = 0, errors = 0;
        double io_ms = 0;
    };
    static std::uint64_t hash(std::span<const std::byte> bytes, std::uint64_t seed = 14695981039346656037ull) {
        for (auto b : bytes) seed = (seed ^ static_cast<std::uint8_t>(b)) * 1099511628211ull;
        return seed;
    }
    void configure(const std::filesystem::path& dir, std::uintmax_t limit, bool clear = false) {
        std::lock_guard lock(mutex_);
        dir_ = dir;
        limit_ = limit;
        if (dir.empty()) { limit_ = 0; return; }
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (ec || !trim(0, clear ? 0 : limit)) {
            ++stats_.errors;
            limit_ = 0;
        }
    }
    Stats take_stats() {
        std::lock_guard lock(mutex_);
        auto result = stats_;
        stats_ = {};
        return result;
    }
    bool enabled() {
        std::lock_guard lock(mutex_);
        return limit_ != 0;
    }
    bool read(std::uint64_t key, std::span<const std::size_t> sizes, Blocks& out) {
        std::lock_guard lock(mutex_);
        Timer timer{stats_};
        if (!limit_) return false;
        ++stats_.misses;
        const auto path = file(key);
        std::uintmax_t bytes = sizeof(key) * 2;
        for (auto size : sizes) {
            if (size > limit_ || bytes > limit_ - size) return false;
            bytes += size;
        }
        std::error_code ec;
        if (std::filesystem::file_size(path, ec) != bytes || ec) return false;
        std::ifstream in(path, std::ios::binary);
        std::uint64_t id = 0, check = 0;
        in.read(reinterpret_cast<char*>(&id), sizeof(id));
        in.read(reinterpret_cast<char*>(&check), sizeof(check));
        if (!in || id != key) return false;
        Blocks blocks;
        auto sum = key;
        for (auto size : sizes) {
            auto& block = blocks.emplace_back(size);
            if (!in.read(reinterpret_cast<char*>(block.data()), static_cast<std::streamsize>(size))) return false;
            sum = hash(std::as_bytes(std::span(block)), sum);
        }
        if (sum != check) return false;
        // A return visit must protect reused map textures from eviction by
        // the next batch of misses. The cache owns these files; touching a
        // timestamp is best effort and never invalidates a verified hit.
        std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), ec);
        out = std::move(blocks);
        --stats_.misses;
        ++stats_.hits;
        stats_.bytes += bytes - 2 * sizeof(key);
        return true;
    }
    void write(std::uint64_t key, const Blocks& blocks) {
        std::lock_guard lock(mutex_);
        Timer timer{stats_};
        if (!limit_) return;
        std::uintmax_t bytes = sizeof(key) * 2;
        auto sum = key;
        for (const auto& block : blocks) {
            bytes += block.size();
            sum = hash(std::as_bytes(std::span(block)), sum);
        }
        if (bytes > limit_) return;
        const auto path = file(key);
        std::error_code ec;
        if (used_ + bytes > limit_ && !trim(bytes, std::max(bytes, limit_ - limit_ / 8))) {
            ++stats_.errors;
            return;
        }
        const auto old = std::filesystem::file_size(path, ec);
        const auto replaced = ec ? 0 : old;
        const auto temp = dir_ / "v1.tmp";
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(&key), sizeof(key));
        out.write(reinterpret_cast<const char*>(&sum), sizeof(sum));
        for (const auto& block : blocks)
            out.write(reinterpret_cast<const char*>(block.data()), static_cast<std::streamsize>(block.size()));
        out.close();
        if (out) std::filesystem::rename(temp, path, ec);
        if (!out || ec) {
            ++stats_.errors;
            std::filesystem::remove(temp, ec);
            return;
        }
        used_ = used_ - std::min(used_, replaced) + bytes;
        ++stats_.writes;
    }
private:
    struct Timer {
        Stats& stats;
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        ~Timer() { stats.io_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-start).count(); }
    };
    std::filesystem::path file(std::uint64_t key) const { return dir_ / ("v1-" + std::to_string(key) + ".astc"); }
    // Scan only at startup and at the high-water mark. Evict least recently used entries in groups.
    bool trim(std::uintmax_t incoming, std::uintmax_t target) {
        namespace fs = std::filesystem;
        struct Entry { fs::file_time_type time; fs::path path; std::uintmax_t size; };
        std::vector<Entry> entries;
        std::error_code ec;
        used_ = 0;
        fs::remove(dir_ / "v1.tmp", ec);
        for (fs::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec)) {
            const auto& path = it->path();
            if (path.extension() != ".astc" || !path.filename().string().starts_with("v1-")) continue;
            const auto size = it->file_size(ec);
            if (ec) return false;
            const auto time = it->last_write_time(ec);
            if (ec) return false;
            entries.push_back({time, path, size});
            used_ += size;
        }
        if (ec) return false;
        std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.time < b.time; });
        for (const auto& entry : entries) {
            if (target && used_ + incoming <= target) break;
            fs::remove(entry.path, ec);
            if (ec) return false;
            used_ -= entry.size;
        }
        return true;
    }
    std::mutex mutex_;
    std::filesystem::path dir_;
    std::uintmax_t used_ = 0, limit_ = 0;
    Stats stats_;
};

inline AstcCache& astc_cache() {
    static AstcCache cache;
    return cache;
}
} // namespace openbl::render
