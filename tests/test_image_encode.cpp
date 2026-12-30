#include "openbl/formats/error.hpp"
#include "openbl/formats/image_encode.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <vector>

using namespace openbl::formats;

TEST_CASE("ASTC 4x4 encodes and decodes a gradient") {
    constexpr std::uint32_t width = 7;
    constexpr std::uint32_t height = 5;
    std::vector<std::uint8_t> rgba(std::size_t{width} * height * 4);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t i = (static_cast<std::size_t>(y) * width + x) * 4;
            rgba[i + 0] = static_cast<std::uint8_t>(x * 255 / (width - 1));
            rgba[i + 1] = static_cast<std::uint8_t>(y * 255 / (height - 1));
            rgba[i + 2] = static_cast<std::uint8_t>((x + y) * 255 / (width + height - 2));
            rgba[i + 3] = 255;
        }
    }
    const auto blocks = encode_astc4x4(rgba, width, height);
    // Partial edge blocks are padded up to 4x4.
    CHECK(blocks.size() == 2 * 2 * 16);
    const auto decoded = decode_astc4x4(blocks, width, height);
    REQUIRE(decoded.size() == rgba.size());
    double total = 0;
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        total += std::abs(static_cast<int>(decoded[i]) - static_cast<int>(rgba[i]));
    }
    CHECK(total / static_cast<double>(rgba.size()) < 8.0);
}

TEST_CASE("ASTC 4x4 keeps a solid colour") {
    const std::vector<std::uint8_t> rgba(4 * 4 * 4);
    for (std::size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i + 0] = 200;
        rgba[i + 1] = 100;
        rgba[i + 2] = 50;
        rgba[i + 3] = 255;
    }
    const auto blocks = encode_astc4x4(rgba, 4, 4);
    REQUIRE(blocks.size() == 16);
    const auto decoded = decode_astc4x4(blocks, 4, 4);
    REQUIRE(decoded.size() == rgba.size());
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        CHECK(std::abs(static_cast<int>(decoded[i]) - static_cast<int>(rgba[i])) <= 2);
    }
}

TEST_CASE("ASTC 4x4 rejects malformed input") {
    CHECK_THROWS_AS(encode_astc4x4({}, 0, 4), FormatError);
    CHECK_THROWS_AS(encode_astc4x4(std::vector<std::uint8_t>(4), 4, 4), FormatError);
    CHECK_THROWS_AS(decode_astc4x4(std::vector<std::uint8_t>(15), 4, 4), FormatError);
}

TEST_CASE("ASTC 4x4 parallel strips cover odd image edges") {
    constexpr unsigned w = 263, h = 257;
    std::vector<std::uint8_t> pixels(w * h * 4, 255);
    for (unsigned y = 0; y < h; ++y)
        for (unsigned x = 0; x < w; ++x)
            pixels[(y*w+x)*4] = static_cast<std::uint8_t>(y / 2);
    const auto blocks = openbl::formats::encode_astc4x4(pixels, w, h);
    const auto rgba = openbl::formats::decode_astc4x4(blocks, w, h);
    REQUIRE(rgba.size() == pixels.size());
    for (unsigned y = 0; y < h; ++y) {
        const auto index = ((y+1)*w-1)*4;
        CHECK(std::abs(int(rgba[index])-int(pixels[index])) <= 5);
    }
}
