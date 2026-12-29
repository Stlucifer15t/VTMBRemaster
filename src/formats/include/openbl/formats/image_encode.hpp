#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace openbl::formats {

// Encodes tightly packed 8-bit RGBA (row-major, top row first) into ASTC LDR
// 4x4 blocks: ceil(width / 4) * ceil(height / 4) blocks of 16 bytes. Partial
// edge blocks repeat the last row and column. Throws FormatError on failure.
std::vector<std::uint8_t> encode_astc4x4(std::span<const std::uint8_t> rgba, std::uint32_t width,
                                         std::uint32_t height);

// Decodes ASTC LDR 4x4 blocks back to tightly packed RGBA8 (the inverse of
// encode_astc4x4, for tests and tools). Throws FormatError on failure.
std::vector<std::uint8_t> decode_astc4x4(std::span<const std::uint8_t> blocks, std::uint32_t width,
                                         std::uint32_t height);

} // namespace openbl::formats
