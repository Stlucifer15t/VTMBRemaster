// The per-draw tables (CommandList::set_shader_data): on Vulkan a structured
// buffer in descriptor set 1; on GLES 3.0, which has no SSBOs, a RGBA32UI
// texture read with Load (texelFetch), the block's first texel given by a small
// uniform buffer (docs/ANDROID_GLES.md §6, Milestone 2.5).
//
// A shader declares its table with SHADER_DATA_F4/U4/U(name) and reads element
// i with SD_F4/U4/U(name, i); the names are kept so both paths read the same.
// In the texture, one texel holds a float4/uint4 (16 bytes); a uint table packs
// four elements to a texel, as the backend writes the block's bytes linearly.
// The desktop Vulkan build compiles this file's texture branch too
// (-DOPENBL_SHADER_DATA_TEXTURE=1) and checks the same pixels come out.

#ifdef OPENBL_SHADER_DATA_TEXTURE

struct ShaderDataBlock {
    uint base; // First texel of this block in openbl_shader_data.
    uint pad0, pad1, pad2;
};
#ifdef OPENBL_SHADER_DATA_BUFFER_VIEW
[[vk::binding(0, 1)]] Buffer<uint4> openbl_shader_data;
#else
[[vk::binding(0, 1)]] Texture2D<uint4> openbl_shader_data;
[[vk::binding(1, 1)]] ConstantBuffer<ShaderDataBlock> openbl_shader_data_block;
#endif
static const uint kShaderDataWidth = 1024; // Texels a row; the backend's width.

// uint texels, not float: the bytes of a float4 or uint4 table are stored as
// they are, so a uint value that happens to be a NaN bit pattern survives.
uint4 sd_texel(uint i) {
#ifdef OPENBL_SHADER_DATA_BUFFER_VIEW
    return openbl_shader_data.Load(int(i));
#else
    const uint at = openbl_shader_data_block.base + i;
    return openbl_shader_data.Load(int3(int(at % kShaderDataWidth), int(at / kShaderDataWidth), 0));
#endif
}
float4 sd_f4(uint i) { return asfloat(sd_texel(i)); }
uint4 sd_u4(uint i) { return sd_texel(i); }
uint sd_u(uint i) {
    const uint4 words = sd_texel(i >> 2);
    const uint k = i & 3;
    return k == 0 ? words.x : (k == 1 ? words.y : (k == 2 ? words.z : words.w));
}

#define SHADER_DATA_F4(name)
#define SHADER_DATA_U4(name)
#define SHADER_DATA_U(name)
#define SD_F4(name, i) sd_f4(i)
#define SD_U4(name, i) sd_u4(i)
#define SD_U(name, i) sd_u(i)

#else

#define SHADER_DATA_F4(name) [[vk::binding(0, 1)]] StructuredBuffer<float4> name
#define SHADER_DATA_U4(name) [[vk::binding(0, 1)]] StructuredBuffer<uint4> name
#define SHADER_DATA_U(name) [[vk::binding(0, 1)]] StructuredBuffer<uint> name
#define SD_F4(name, i) ((name)[i])
#define SD_U4(name, i) ((name)[i])
#define SD_U(name, i) ((name)[i])

#endif
