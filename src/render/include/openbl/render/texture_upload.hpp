#pragma once

#include "openbl/formats/vtf.hpp"
#include "openbl/rhi/rhi.hpp"

#include <memory>
#include <vector>

namespace openbl::render {

// Uploads the VTF's available mip chain. Block-compressed formats are uploaded
// as-is when the device takes them (Device::supports_format); otherwise DXT
// textures are transcoded to ASTC 4x4 when the device takes it, or decoded to
// RGBA8 on the CPU and, when a lower mip exists, the largest mip is skipped to
// limit GPU memory. Other formats are decoded to RGBA8 on the CPU. Texels stay
// as stored (UNORM): shaders decode colour themselves (shaders/color.hlsli).
// `frame` selects one frame of an animated texture.
// Throws formats::FormatError if no image data is present.
std::unique_ptr<rhi::Texture> upload_vtf(rhi::Device& device, const formats::VtfTexture& vtf,
                                         std::uint32_t frame = 0);

// upload_vtf in two steps, the first on any thread: the texture's
// description and, where its texels are decoded on the CPU or a cube's faces
// gathered, each mip's texels (otherwise the VTF's own are uploaded).
// Throws formats::FormatError if no image data is present.
struct PreparedTexture {
    rhi::TextureDesc desc;
    std::uint32_t frame = 0;
    std::vector<std::vector<std::uint8_t>> blocks; // Empty: the VTF's mips as stored.
};
// `device` is asked whether it takes the VTF's block-compressed format
// (Device::supports_format): when it does not, the texture is decoded to
// RGBA8, as a format with no native mapping already is. Null: as if it did.
PreparedTexture prepare_vtf(const formats::VtfTexture& vtf, std::uint32_t frame = 0,
                            const rhi::Device* device = nullptr);
// OpenBL's: a cube map made `size` texels a side (a power of two), RGBA8 with
// every mip and updatable, its faces the VTF's largest scaled up bilinearly
// (each clamped at its own edges): what a map's cubemap shows until it is
// drawn again from the map (docs/RENDERING.md#cubemaps-drawn-from-the-map).
// Anything but a square cube map is prepared as prepare_vtf does.
PreparedTexture prepare_cube_upscaled(const formats::VtfTexture& vtf, std::uint32_t size,
                                      const rhi::Device* device = nullptr);
// `vtf` must be the one `prepared` was made from.
std::unique_ptr<rhi::Texture> upload_prepared(rhi::Device& device, const formats::VtfTexture& vtf,
                                              const PreparedTexture& prepared);

// A small two-colour checkerboard, used when a texture is missing.
std::unique_ptr<rhi::Texture> create_checker_texture(rhi::Device& device);

} // namespace openbl::render
