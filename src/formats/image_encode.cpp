#include "openbl/formats/image_encode.hpp"

#include "openbl/formats/error.hpp"

#include <astcenc.h>

#include <mutex>
#include <string>

namespace openbl::formats {

namespace {

// One shared encoder/decoder context, guarded: astcenc contexts are not
// thread-safe and allocating one loads its search tables. Textures are encoded
// once each, on the thread that loads them.
std::mutex& astc_mutex() {
    static std::mutex mutex;
    return mutex;
}

astcenc_context* astc_context() {
    static astcenc_context* context = nullptr;
    if (context) {
        return context;
    }
    astcenc_config config{};
    astcenc_error error = astcenc_config_init(ASTCENC_PRF_LDR, 4, 4, 1, ASTCENC_PRE_FAST, 0, &config);
    if (error != ASTCENC_SUCCESS) {
        throw FormatError("ASTC: config_init failed (" + std::to_string(error) + ")");
    }
    error = astcenc_context_alloc(&config, 1, &context, nullptr);
    if (error != ASTCENC_SUCCESS) {
        context = nullptr;
        throw FormatError("ASTC: context_alloc failed (" + std::to_string(error) + ")");
    }
    return context;
}

std::size_t astc_blocks(std::uint32_t width, std::uint32_t height) {
    return std::size_t{(width + 3) / 4} * ((height + 3) / 4);
}

} // namespace

std::vector<std::uint8_t> encode_astc4x4(std::span<const std::uint8_t> rgba, std::uint32_t width,
                                         std::uint32_t height) {
    if (width == 0 || height == 0) {
        throw FormatError("ASTC: zero image size");
    }
    if (rgba.size() < std::size_t{width} * height * 4) {
        throw FormatError("ASTC: RGBA data too short");
    }
    std::vector<std::uint8_t> out(astc_blocks(width, height) * 16);
    const std::lock_guard lock(astc_mutex());
    astcenc_image image{};
    image.dim_x = width;
    image.dim_y = height;
    image.dim_z = 1;
    image.data_type = ASTCENC_TYPE_U8;
    void* planes[1] = {const_cast<std::uint8_t*>(rgba.data())};
    image.data = planes;
    const astcenc_swizzle swizzle{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
    const astcenc_error error =
        astcenc_compress_image(astc_context(), &image, &swizzle, out.data(), out.size(), 0);
    if (error != ASTCENC_SUCCESS) {
        throw FormatError("ASTC: compress failed (" + std::to_string(error) + ")");
    }
    astcenc_compress_reset(astc_context());
    return out;
}

std::vector<std::uint8_t> decode_astc4x4(std::span<const std::uint8_t> blocks, std::uint32_t width,
                                         std::uint32_t height) {
    if (width == 0 || height == 0) {
        throw FormatError("ASTC: zero image size");
    }
    const std::size_t size = astc_blocks(width, height) * 16;
    if (blocks.size() < size) {
        throw FormatError("ASTC: block data too short");
    }
    std::vector<std::uint8_t> out(std::size_t{width} * height * 4);
    const std::lock_guard lock(astc_mutex());
    astcenc_image image{};
    image.dim_x = width;
    image.dim_y = height;
    image.dim_z = 1;
    image.data_type = ASTCENC_TYPE_U8;
    void* planes[1] = {out.data()};
    image.data = planes;
    const astcenc_swizzle swizzle{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
    const astcenc_error error =
        astcenc_decompress_image(astc_context(), blocks.data(), size, &image, &swizzle, 0);
    if (error != ASTCENC_SUCCESS) {
        throw FormatError("ASTC: decompress failed (" + std::to_string(error) + ")");
    }
    astcenc_decompress_reset(astc_context());
    return out;
}

} // namespace openbl::formats
