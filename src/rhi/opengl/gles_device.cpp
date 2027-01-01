// The OpenGL ES backend (docs/ANDROID_GLES.md).
//
// Texture buffers stream per-draw shader data on GLES 3.1 devices with
// GL_EXT_texture_buffer. Other devices use RGBA32UI textures. The window is drawn into an
// offscreen FBO whose orientation matches Vulkan's (row 0 = the scene's top),
// so SV_Position and screen-space sampling keep their meaning; end_frame()
// flips it once when presenting.
//
// The context itself belongs to the platform layer (platform::GlesContext): SDL
// owns EGL, the config and the surface, and Android owns when the surface comes
// and goes. This file is only GL.

#include "openbl/rhi/opengl.hpp"

#include "openbl/platform/window.hpp"

#include "openbl_gamma_ps.h"
#include "openbl_gamma_vs.h"
#include "openbl_present_ps.h"
#include "openbl_present_vs.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>

#if defined(__ANDROID__)
#include <dirent.h>
#include <dlfcn.h>
#include <sys/resource.h>
#endif
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(OPENBL_HAVE_GLES)
#include <GLES3/gl32.h>
#endif

// Extension tokens the NDK's GLES3/gl3.h may not declare (the extensions are
// queried at run time; these are only the constants).
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef GL_BGRA_EXT
#define GL_BGRA_EXT 0x80E1
#endif
#ifndef GL_BGRA8_EXT
#define GL_BGRA8_EXT 0x93A1
#endif
#ifndef GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT3_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif
#ifndef GL_COMPRESSED_RGBA_ASTC_4x4_KHR
#define GL_COMPRESSED_RGBA_ASTC_4x4_KHR 0x93B0
#endif
#ifndef GL_COMPRESSED_SRGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_SRGB_S3TC_DXT1_EXT 0x8C4C
#endif
#ifndef GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT 0x8C4D
#endif
#ifndef GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT 0x8C4E
#endif
#ifndef GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT 0x8C4F
#endif

namespace openbl::rhi {
namespace {

#if defined(OPENBL_HAVE_GLES)

[[noreturn]] void fail(const char* what) {
    throw std::runtime_error(std::string("gles: ") + what);
}

const char* str_or_none(const GLubyte* s) {
    return s ? reinterpret_cast<const char*>(s) : "(none)";
}

void log_string(const char* label, GLenum name) {
    std::cout << "gles: " << label << ": " << str_or_none(glGetString(name)) << "\n";
}

// GL objects are created and destroyed on the context thread. These are
// live payload estimates, excluding driver copies, renderbuffers and streams.
thread_local std::uint64_t live_texture_bytes = 0, live_geometry_bytes = 0;

// A driver callback may run on a worker. Only the context thread writes
// the saved message to the game's log, at its next error check.
std::mutex driver_message_mutex;
char driver_message[1024]{};

void log_load_memory(const char* stage) {
    std::cout << "gles: " << stage << " live_texture_bytes=" << live_texture_bytes
              << " live_geometry_bytes=" << live_geometry_bytes;
#if defined(__ANDROID__)
    if (auto* dir = opendir("/proc/self/fd")) {
        int count = 0;
        while (const auto* entry = readdir(dir)) {
            if (entry->d_name[0] != '.') ++count;
        }
        closedir(dir);
        std::cout << " open_fds=" << count - 1;
    }
    rlimit limit{};
    if (getrlimit(RLIMIT_NOFILE, &limit) == 0) std::cout << " fd_limit=" << limit.rlim_cur;
    for (const char* path : {"/proc/self/status", "/proc/meminfo"}) {
        if (auto* file = std::fopen(path, "r")) {
            char line[256];
            while (std::fgets(line, sizeof(line), file)) {
                const std::string_view field(line);
                if (field.starts_with("VmRSS:") || field.starts_with("VmHWM:") ||
                    field.starts_with("MemAvailable:") || field.starts_with("SwapFree:")) {
                    std::cout << ' ' << field.substr(0, field.find('\n'));
                }
            }
            std::fclose(file);
        }
    }
#endif
    std::cout << '\n' << std::flush;
}

// Reports a driver refusal instead of letting it show up as a black frame two
// milestones later: on a phone the log is all there is.
bool check_gl(const char* where) {
    bool ok = true;
    for (GLenum error = glGetError(); error != GL_NO_ERROR; error = glGetError()) {
        {
            const std::lock_guard lock(driver_message_mutex);
            if (driver_message[0]) std::cout << driver_message << '\n';
            driver_message[0] = 0;
        }
        std::cout << "gles error " << std::hex << "0x" << error << std::dec << " at " << where << "\n";
        if (error == GL_OUT_OF_MEMORY) log_load_memory("out of memory");
        ok = false;
    }
    return ok;
}

void check_fbo(const char* where) {
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::cout << "gles framebuffer incomplete at " << where << ": 0x" << std::hex << status << std::dec << "\n";
        fail(where);
    }
}

std::uint64_t estimated_texture_bytes(const TextureDesc& desc) {
    std::uint64_t total = 0;
    std::uint32_t width = desc.width;
    std::uint32_t height = desc.height;
    const std::uint64_t faces = desc.cube ? 6 : 1;
    for (std::uint32_t mip = 0; mip < desc.mip_levels; ++mip) {
        total += static_cast<std::uint64_t>(format_image_size(desc.format, width, height)) * faces;
        width = std::max(1u, width / 2);
        height = std::max(1u, height / 2);
    }
    return total;
}

const char* format_name(Format format) {
    switch (format) {
    case Format::Undefined: return "Undefined";
    case Format::RGBA8_UNorm: return "RGBA8_UNorm";
    case Format::RGBA8_sRGB: return "RGBA8_sRGB";
    case Format::BGRA8_UNorm: return "BGRA8_UNorm";
    case Format::BGRA8_sRGB: return "BGRA8_sRGB";
    case Format::BC1_UNorm: return "BC1_UNorm";
    case Format::BC1_sRGB: return "BC1_sRGB";
    case Format::BC2_UNorm: return "BC2_UNorm";
    case Format::BC2_sRGB: return "BC2_sRGB";
    case Format::BC3_UNorm: return "BC3_UNorm";
    case Format::BC3_sRGB: return "BC3_sRGB";
    case Format::ASTC_4x4_UNorm: return "ASTC_4x4_UNorm";
    case Format::R32_Float: return "R32_Float";
    case Format::RG32_Float: return "RG32_Float";
    case Format::RGB32_Float: return "RGB32_Float";
    case Format::RGBA32_Float: return "RGBA32_Float";
    case Format::RGBA16_Float: return "RGBA16_Float";
    case Format::RGBA16_UInt: return "RGBA16_UInt";
    case Format::RGBA8_UInt: return "RGBA8_UInt";
    case Format::D32_Float: return "D32_Float";
    }
    return "Unknown";
}

// The GL target a texture is bound to.
GLenum texture_target(const TextureDesc& desc) {
    return desc.cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
}

// Saves and restores the active texture unit and the binding on it, so making
// or uploading a texture does not disturb what a draw has bound.
class TextureBindingGuard {
public:
    explicit TextureBindingGuard(GLenum target) : target_(target) {
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit_);
        GLint prev = 0;
        glGetIntegerv(target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_BINDING_CUBE_MAP : GL_TEXTURE_BINDING_2D, &prev);
        previous_ = static_cast<GLuint>(prev);
    }
    ~TextureBindingGuard() {
        glActiveTexture(static_cast<GLenum>(unit_));
        glBindTexture(target_, previous_);
    }
    TextureBindingGuard(const TextureBindingGuard&) = delete;
    TextureBindingGuard& operator=(const TextureBindingGuard&) = delete;

private:
    GLenum target_;
    GLint unit_ = GL_TEXTURE0;
    GLuint previous_ = 0;
};

// One texture format's GL internal format, upload format and type.
struct GlFormat {
    GLenum internal = 0;
    GLenum format = 0;
    GLenum type = 0;
    bool compressed = false;
    bool integer = false;
};

GlFormat gl_format(Format f, bool bgra_supported) {
    switch (f) {
    case Format::RGBA8_UNorm: return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
    case Format::RGBA8_sRGB: return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE};
    case Format::BGRA8_UNorm:
        if (bgra_supported) {
            return {GL_BGRA8_EXT, GL_BGRA_EXT, GL_UNSIGNED_BYTE};
        }
        return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE}; // converted on the CPU
    case Format::BGRA8_sRGB: return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE}; // converted on the CPU
    case Format::BC1_UNorm: return {GL_COMPRESSED_RGB_S3TC_DXT1_EXT, 0, 0, true};
    case Format::BC1_sRGB: return {GL_COMPRESSED_SRGB_S3TC_DXT1_EXT, 0, 0, true};
    case Format::BC2_UNorm: return {GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, 0, 0, true};
    case Format::BC2_sRGB: return {GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT, 0, 0, true};
    case Format::BC3_UNorm: return {GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, 0, 0, true};
    case Format::BC3_sRGB: return {GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT, 0, 0, true};
    case Format::ASTC_4x4_UNorm: return {GL_COMPRESSED_RGBA_ASTC_4x4_KHR, 0, 0, true};
    case Format::R32_Float: return {GL_R32F, GL_RED, GL_FLOAT};
    case Format::RG32_Float: return {GL_RG32F, GL_RG, GL_FLOAT};
    case Format::RGB32_Float: return {GL_RGB32F, GL_RGB, GL_FLOAT};
    case Format::RGBA32_Float: return {GL_RGBA32F, GL_RGBA, GL_FLOAT};
    case Format::RGBA16_Float: return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT};
    case Format::RGBA16_UInt: return {GL_RGBA16UI, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, false, true};
    case Format::RGBA8_UInt: return {GL_RGBA8UI, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, false, true};
    case Format::D32_Float: return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT};
    case Format::Undefined: break;
    }
    fail("unsupported texture format");
}

// Vertex attribute layout for a Format (size, type, normalized, integer).
struct GlAttribute {
    GLint size = 0;
    GLenum type = 0;
    GLboolean normalized = GL_FALSE;
    bool integer = false;
};

GlAttribute gl_attribute(Format f) {
    switch (f) {
    case Format::R32_Float: return {1, GL_FLOAT, GL_FALSE, false};
    case Format::RG32_Float: return {2, GL_FLOAT, GL_FALSE, false};
    case Format::RGB32_Float: return {3, GL_FLOAT, GL_FALSE, false};
    case Format::RGBA32_Float: return {4, GL_FLOAT, GL_FALSE, false};
    case Format::RGBA16_Float: return {4, GL_HALF_FLOAT, GL_FALSE, false};
    case Format::RGBA16_UInt: return {4, GL_UNSIGNED_SHORT, GL_FALSE, true};
    case Format::RGBA8_UInt: return {4, GL_UNSIGNED_BYTE, GL_FALSE, true};
    case Format::RGBA8_UNorm: return {4, GL_UNSIGNED_BYTE, GL_TRUE, false};
    case Format::BGRA8_UNorm: return {4, GL_UNSIGNED_BYTE, GL_TRUE, false};
    default: break;
    }
    fail("unsupported vertex attribute format");
}

// A GLSL ES source with `#define` lines inserted after its #version line
// (specialization constants are #ifndef-guarded macros in SPIRV-Cross output).
std::string with_defines(std::span<const char> source, const std::vector<std::string>& defines) {
    std::string out;
    if (source.empty() || source[0] == '\0') {
        return out;
    }
    const std::string_view text(source.data(), source.size());
    std::size_t at = 0;
    if (text.rfind("#version", 0) == 0) {
        at = text.find('\n');
        at = at == std::string_view::npos ? text.size() : at + 1;
    }
    out.reserve(text.size() + 128);
    out.append(text.substr(0, at));
    for (const std::string& d : defines) {
        out += d;
        out += '\n';
    }
    out.append(text.substr(at));
    return out;
}

GLuint compile_shader(GLenum stage, const std::string& source, const char* label) {
    const GLuint shader = glCreateShader(stage);
    const char* ptr = source.c_str();
    const GLint len = static_cast<GLint>(source.size());
    glShaderSource(shader, 1, &ptr, &len);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint log_len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &log_len);
        std::string log(static_cast<std::size_t>(std::max(log_len, 1)), '\0');
        glGetShaderInfoLog(shader, log_len, nullptr, log.data());
        glDeleteShader(shader);
        std::cout << "gles: shader compile failed (" << label << "):\n" << log << "\n";
        throw std::runtime_error(std::string("gles: shader compile failed: ") + label);
    }
    return shader;
}

// Finds the texture unit for a combined sampler uniform name
// (SPIRV_Cross_Combined<image><sampler>) from the shader's image table.
std::optional<std::uint32_t> unit_for_sampler(std::string_view name,
                                              std::span<const ShaderImageBinding> images) {
    constexpr std::string_view kPrefix = "SPIRV_Cross_Combined";
    if (name.rfind(kPrefix, 0) != 0) {
        return std::nullopt;
    }
    const std::string_view rest = name.substr(kPrefix.size());
    std::optional<std::uint32_t> best;
    std::size_t best_len = 0;
    for (const ShaderImageBinding& image : images) {
        if (!image.name || image.name[0] == '\0') {
            continue;
        }
        const std::string_view image_name(image.name);
        if (rest.size() >= image_name.size() && rest.substr(0, image_name.size()) == image_name &&
            image_name.size() > best_len) {
            best = image.unit;
            best_len = image_name.size();
        }
    }
    return best;
}

class GlesDevice;

// One GL texture, its description and (for render targets) the FBOs that draw
// into it. The RHI's Texture is the color texture of a render target too.
class GlesTexture final : public Texture {
public:
    GlesTexture(const TextureDesc& desc, GLuint id) : desc_(desc), id_(id) {
        live_texture_bytes += estimated_texture_bytes(desc_);
    }
    ~GlesTexture() override;
    const TextureDesc& desc() const override { return desc_; }
    GLuint id() const { return id_; }
    GLenum target() const { return texture_target(desc_); }
    void resize_lamp_attachment(std::uint32_t side) {
        glBindTexture(GL_TEXTURE_2D, id_);
        const bool depth = desc_.format == Format::D32_Float;
        glTexImage2D(GL_TEXTURE_2D, 0, depth ? GL_DEPTH_COMPONENT32F : GL_RGBA8,
                     static_cast<GLsizei>(side), static_cast<GLsizei>(side), 0,
                     depth ? GL_DEPTH_COMPONENT : GL_RGBA, depth ? GL_FLOAT : GL_UNSIGNED_BYTE, nullptr);
        live_texture_bytes -= estimated_texture_bytes(desc_);
        desc_.width = desc_.height = side;
        live_texture_bytes += estimated_texture_bytes(desc_);
    }

private:
    TextureDesc desc_;
    GLuint id_ = 0;
};

class GlesBuffer final : public Buffer {
public:
    GlesBuffer(GLuint id, std::size_t size, BufferUsage usage) : id_(id), size_(size), usage_(usage) {
        live_geometry_bytes += size_;
    }
    ~GlesBuffer() override;
    std::size_t size() const override { return size_; }
    GLuint id() const { return id_; }
    BufferUsage usage() const { return usage_; }

private:
    GLuint id_ = 0;
    std::size_t size_ = 0;
    BufferUsage usage_ = BufferUsage::Vertex;
};

class GlesSampler final : public Sampler {
public:
    explicit GlesSampler(GLuint id) : id_(id) {}
    ~GlesSampler() override;
    GLuint id() const { return id_; }

private:
    GLuint id_ = 0;
};

// A render target: a single-sample color texture (the one texture() returns),
// a depth texture when sampled_depth, and an FBO. Multisampled targets draw
// into renderbuffers and resolve into the color/depth textures at pass end.
class GlesRenderTarget final : public RenderTarget {
public:
    GlesRenderTarget(GlesDevice& device, std::uint32_t width, std::uint32_t height, std::uint32_t samples,
                     bool sampled_depth, Format format);
    ~GlesRenderTarget() override;
    const Texture& texture() const override { return *color_; }
    const Texture* depth_texture() const override { return depth_tex_.get(); }

    GLuint draw_fbo() const { return samples_ > 1 ? msaa_fbo_ : fbo_; }
    GLuint resolve_fbo() const { return fbo_; }
    GLuint msaa_fbo() const { return msaa_fbo_; }
    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
    std::uint32_t samples() const { return samples_; }
    Format format() const { return format_; }
    bool sampled_depth() const { return depth_tex_ != nullptr; }
    GlesTexture& color() { return *color_; }
    bool needs_initial_clear() const override { return false; } // Constructor clears both attachments.
    void defer_lamp_storage(std::uint32_t side) { width_ = height_ = side; }
    void ensure_lamp_storage() const {
        if (color_->desc().width == width_) return;
        // Keep both texture names and objects stable: the world's material
        // groups already reference the depth texture. First use clears it.
        TextureBindingGuard guard(GL_TEXTURE_2D);
        color_->resize_lamp_attachment(width_);
        depth_tex_->resize_lamp_attachment(width_);
        if (!check_gl("lamp map storage")) fail("lamp map storage failed");
        check_fbo("lamp map FBO");
    }

private:
    GlesDevice& device_;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::uint32_t samples_ = 1;
    Format format_ = Format::RGBA8_UNorm;
    std::unique_ptr<GlesTexture> color_;
    std::unique_ptr<GlesTexture> depth_tex_;
    GLuint fbo_ = 0;
    GLuint depth_rb_ = 0;
    GLuint msaa_fbo_ = 0;
    GLuint msaa_color_rb_ = 0;
    GLuint msaa_depth_rb_ = 0;
};

// A pipeline: one VAO (attributes + vertex layout), the vertex shader and up
// to four linked programs (alpha-to-coverage × float target specialization
// constants), compiled lazily.
class GlesPipeline final : public Pipeline {
public:
    GlesPipeline(GlesDevice& device, const PipelineDesc& desc);
    ~GlesPipeline() override;
    const PipelineDesc& desc() const { return desc_; }
    GLuint vao() const { return vao_; }
    GLuint program(bool alpha_to_coverage, bool float_target) const;
    std::uint32_t es_version() const { return es_version_; }
    std::uint32_t push_size() const { return desc_.push_constant_size; }
    bool row_major_push_matrix() const { return row_major_push_matrix_; }

private:
    GlesDevice& device_;
    PipelineDesc desc_;
    GLuint vao_ = 0;
    GLuint vs_ = 0;
    mutable GLuint fs_[2][2] = {};
    mutable GLuint programs_[2][2] = {};
    std::uint32_t es_version_ = 300;
    bool row_major_push_matrix_ = false;
};

class GlesBindGroup final : public BindGroup {
public:
    GlesBindGroup(std::vector<const GlesTexture*> textures, const GlesSampler* sampler)
        : textures_(std::move(textures)), sampler_(sampler) {}
    const std::vector<const GlesTexture*>& textures() const { return textures_; }
    const GlesSampler* sampler() const { return sampler_; }

private:
    std::vector<const GlesTexture*> textures_;
    const GlesSampler* sampler_ = nullptr;
};

class GlesCommandList final : public CommandList {
public:
    explicit GlesCommandList(GlesDevice& device) : device_(device) {}
    void set_pipeline(const Pipeline& pipeline) override;
    void set_bind_group(const BindGroup& group) override;
    void set_vertex_buffer(const Buffer& buffer, std::size_t offset) override;
    void set_index_buffer(const Buffer& buffer, std::size_t offset) override;
    void push_constants(const void* data, std::uint32_t size) override;
    ShaderDataRef set_shader_data(const void* data, std::size_t size) override;
    void bind_shader_data(ShaderDataRef ref) override;
    void set_scissor(std::int32_t x, std::int32_t y, std::uint32_t width, std::uint32_t height) override;
    void draw_indexed(std::uint32_t index_count, std::uint32_t first_index, std::int32_t vertex_offset) override;
    void begin_render_target(const RenderTarget& target, const float clear_color[4]) override;
    void end_render_target() override;
    void end_color_target() override;
    void resume_render_target(const RenderTarget& target) override;
    void clear_depth() override;
    void copy_to_cube_face(const RenderTarget& source, const Texture& cube, std::uint32_t face) override;
    void generate_mips(const Texture& texture) override;
    void gpu_checkpoint(const char* label) override;

    // Frame state, set by GlesDevice::begin_frame/end_frame.
    void reset_frame();
    void report_frame();
    void upload_push(const void* bytes, std::size_t size);
    void set_window_target(GLuint fbo, std::uint32_t width, std::uint32_t height, std::uint32_t samples);
    void restore_window_target();
    void clear_window_if_needed();
    void apply_vertex_layout();
    void apply_pipeline_state();
    void bind_texture_unit(std::uint32_t unit, const GlesTexture& texture, const GlesSampler* sampler);
    void bind_shader_data_texture();
    void draw_gamma(const GlesPipeline& pipeline, GLuint frame_texture, const GlesSampler& sampler, float exponent,
                    std::uint32_t width, std::uint32_t height);
    void draw_present(const GlesPipeline& pipeline, GLuint frame_texture, const GlesSampler& sampler);

    GlesDevice& device_;
    const GlesPipeline* pipeline_ = nullptr;
    const GlesBindGroup* bind_group_ = nullptr;
    const GlesBuffer* vertex_buffer_ = nullptr;
    std::size_t vertex_offset_ = 0;
    const GlesBuffer* index_buffer_ = nullptr;
    std::size_t index_offset_ = 0;

    GLuint current_fbo_ = 0;
    std::uint32_t current_width_ = 0;
    std::uint32_t current_height_ = 0;
    std::uint32_t current_samples_ = 1;
    Format current_format_ = Format::RGBA8_UNorm;
    const GlesRenderTarget* target_ = nullptr;
    bool target_active_ = false;
    bool window_used_ = false;
    FrameDesc window_clear_{};
    bool clear_pending_ = false;
    bool in_frame_ = false;
    bool pipeline_state_dirty_ = true;
    GLuint bound_vao_ = 0;
    GLuint bound_index_buffer_ = 0;
    int shader_data_slot_ = -1;

    // Window target (restored after render targets).
    GLuint window_fbo_ = 0;
    std::uint32_t window_width_ = 0;
    std::uint32_t window_height_ = 0;
    std::uint32_t window_samples_ = 1;

    // The shader data ring's per-block state: which slot each placed block
    // (by its ref) uses, and the global block counter that picks slots (it
    // never resets, so the ring keeps its depth across frames too).
    std::unordered_map<std::size_t, int> shader_data_blocks_;
    std::size_t shader_data_block_ = 0;
    // Keep copies because renderers reuse their scratch buffers between passes.
    struct CachedBlock { std::size_t block, offset, size; };
    std::vector<CachedBlock> cached_blocks_;
    std::vector<std::uint8_t> cached_bytes_;
    std::size_t reused_bytes_ = 0, reused_blocks_ = 0;
    struct Range { GLuint buffer; GLintptr offset; GLsizeiptr size; };
    std::vector<GLuint> views_;
    std::size_t view_count_ = 0;
    // A bank is safe to map without waiting only after its last draw retires.
    static constexpr std::size_t page_capacity = 2 * 1024 * 1024;
    static_assert(page_capacity >= kMaxShaderDataSize);
    std::array<std::vector<GLuint>, 2> pages_;
    std::array<GLsync, 2> shader_fences_{};
    bool shader_map_safe_ = false;
    bool shader_fences_ok_ = true;
    std::size_t shader_bank() const { return diagnostic_frame_ % pages_.size(); }
    void begin_shader_writes();
    void end_shader_writes();
    void add_shader_page(std::vector<GLuint>& bank);
    std::size_t page_ = 0, page_cursor_ = 0;
    std::uint64_t bound_range_ = ~std::uint64_t{0};
    ShaderDataRef stream_data(const void* data, std::size_t size);

    // Per-frame push-constant UBO ring.
    std::vector<std::uint8_t> push_scratch_, data_scratch_;
    std::uint64_t upload_calls_ = 0;
    std::uint64_t skipped_pipeline_ = 0;
    std::uint64_t skipped_textures_ = 0;
    std::uint64_t skipped_vertex_ = 0;
    std::uint64_t skipped_index_ = 0;
    std::uint64_t skipped_shader_bind_ = 0;
    std::uint64_t skipped_vao_ = 0;
    std::size_t push_cursor_ = 0;
    bool map_push_ = true; // Fall back permanently if the driver refuses mapping.
    bool fresh_push_store_ = true;

    // CPU time inside GLES calls, not GPU elapsed time. No glFinish or
    // synchronous GPU query is added: distinguish uploads/driver stalls from
    // CPU scene preparation without forcing the behaviour being measured.
    enum Call { PipelineCall, TexturesCall, VertexCall, PushCall, UploadCall, RangeCall, DataCall, BindDataCall, DrawCall, ShaderMap, ShaderSubdata, ShaderView, CallCount };
    struct CallStats { double ms = 0; std::uint64_t calls = 0; };
    struct CallTimer {
        CallStats* stats;
        std::chrono::steady_clock::time_point start;
        explicit CallTimer(CallStats* s) : stats(s), start(s ? std::chrono::steady_clock::now()
                                                          : std::chrono::steady_clock::time_point{}) {}
        ~CallTimer() {
            if (stats) {
                stats->ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                ++stats->calls;
            }
        }
    };
    CallStats* measured(Call c) { return measure_calls_ ? &call_stats_[c] : nullptr; }
    std::array<CallStats, CallCount> call_stats_{};
    std::chrono::steady_clock::time_point frame_start_;
    std::uint64_t diagnostic_frame_ = 0, slow_reports_ = 0, data_bytes_ = 0, data_upload_rows_ = 0;
    std::uint64_t triangles_ = 0, push_wraps_ = 0;
    std::uint64_t shadow_start_ = 0, shadow_triangles_ = 0;
    std::uint64_t last_texture_count_ = 0;
    bool check_load_passes_ = false;
    std::uint32_t largest_target_w_ = 0, largest_target_h_ = 0;
    bool measure_calls_ = true;
};

// Clears an FBO's color and/or depth without disturbing the caller's state.
void clear_fbo(GLuint fbo, bool color, bool depth) {
    GLint prev_fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean color_mask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    GLboolean depth_mask = GL_TRUE;
    glGetBooleanv(GL_COLOR_WRITEMASK, color_mask);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepthf(0.0f);
    GLbitfield bits = 0;
    if (color) bits |= GL_COLOR_BUFFER_BIT;
    if (depth) bits |= GL_DEPTH_BUFFER_BIT;
    glClear(bits);
    glColorMask(color_mask[0], color_mask[1], color_mask[2], color_mask[3]);
    glDepthMask(depth_mask);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev_fbo));
}

GlesTexture::~GlesTexture() {
    live_texture_bytes -= estimated_texture_bytes(desc_);
    if (id_) glDeleteTextures(1, &id_);
}
GlesBuffer::~GlesBuffer() {
    live_geometry_bytes -= size_;
    if (id_) glDeleteBuffers(1, &id_);
}
GlesSampler::~GlesSampler() {
    if (id_) glDeleteSamplers(1, &id_);
}


class GlesDevice final : public Device {
public:
    GlesDevice(platform::Window& window, const GlesOptions& options);
    ~GlesDevice() override;

    DeviceInfo info() const override { return info_; }
    bool supports_format(Format format) const override;
    std::unique_ptr<Buffer> create_buffer(const BufferDesc& desc, std::span<const std::byte> data) override;
    std::unique_ptr<Texture> create_texture(const TextureDesc& desc,
                                            std::span<const std::span<const std::byte>> mips) override;
    bool update_texture(const Texture& texture, std::span<const std::byte> pixels) override;
    bool update_texture_region(const Texture& texture, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                               std::uint32_t height, std::span<const std::byte> pixels) override;
    void begin_uploads() override { log_load_memory("map uploads begin"); }
    void end_uploads() override { log_load_memory("map uploads end"); }
    std::unique_ptr<Sampler> create_sampler(const SamplerDesc& desc) override;
    std::unique_ptr<RenderTarget> create_render_target(std::uint32_t width, std::uint32_t height,
                                                       std::uint32_t samples = 1, bool sampled_depth = false,
                                                       Format format = Format::Undefined) override;
    std::unique_ptr<Pipeline> create_pipeline(const PipelineDesc& desc) override;
    std::unique_ptr<Pipeline> create_static_world_pipeline(const PipelineDesc& desc) override;
    std::unique_ptr<RenderTarget> create_lamp_shadow_target(std::uint32_t side) override {
        auto map = std::make_unique<GlesRenderTarget>(*this, 1, 1, 1, true, Format::Undefined);
        map->defer_lamp_storage(side);
        return map;
    }
    std::unique_ptr<BindGroup> create_bind_group(const Pipeline& pipeline, const Sampler& sampler,
                                                 std::span<const Texture* const> textures) override;

    CommandList* begin_frame(const FrameDesc& desc) override;
    void end_frame() override;
    std::uint32_t frame_width() const override { return width_; }
    std::uint32_t frame_height() const override { return height_; }
    Format color_format() const override { return Format::RGBA8_UNorm; }
    Format depth_format() const override { return Format::D32_Float; }

    void set_output_gamma(float exponent) override { output_gamma_ = exponent; }
    void set_msaa(std::uint32_t samples) override;
    std::uint32_t msaa() const override { return window_samples_; }
    void set_frame_size(std::uint32_t w, std::uint32_t h) override {
        frame_w_ = w;
        frame_h_ = h;
    }
    void prepare_float_targets(bool wanted) override { float_targets_ = wanted; }
    void set_vsync(bool on) override;
    void request_capture() override { capture_requested_ = true; }
    std::optional<CapturedImage> take_capture() override;
    void prepare_target_replacement() override {
        // Bind groups are CPU-only. GL retains the resources of submitted
        // draws through deletion on this context. Invalidate the pointer cache
        // before a new group can reuse an old address; no glFinish required.
        list_.bind_group_ = nullptr;
    }
    void wait_idle() override {
        if (!list_.in_frame_) {
            glFinish(); // Includes shutdown; never throw from a destructor.
            return;
        }
        if (!check_gl("pending before glFinish")) fail("error pending before GPU wait");
        std::cout << "gles: wait_idle frame=" << frames_ + 1 << " in_frame=" << list_.in_frame_
                  << " triangles=" << list_.triangles_ << " shader_views=" << list_.view_count_
                  << " timer=" << gpu_timer_.active << " timestamps=" << gpu_pass_timer_.active << '\n';
        log_load_memory("before GPU wait");
        glFinish();
        if (!check_gl("glFinish in wait_idle")) fail("GPU wait failed");
        std::cout << "gles: GPU wait completed\n" << std::flush;
    }

    // What the command list and the GL objects need from the device.
    platform::GlesContext& context() { return context_; }
    bool has_bgra() const { return has_bgra_; }
    bool has_color_buffer_float() const { return has_color_buffer_float_; }
    bool has_s3tc() const { return has_s3tc_; }
    bool has_gles_31() const { return major_version_ > 3 || (major_version_ == 3 && minor_version_ >= 1); }
    std::uint32_t max_texture_units() const { return max_texture_units_; }
    std::uint32_t max_samples() const { return max_samples_; }
    float max_anisotropy() const { return max_anisotropy_; }
    std::size_t uniform_align() const { return uniform_align_; }
    void (*texture_range)(GLenum, GLenum, GLuint, GLintptr, GLsizeiptr) = nullptr;
    std::size_t storage_align() const { return storage_align_; }
    std::span<const char> source(const ShaderCode& code) const {
        if (storage_align_ && !code.glsl_es_storage.empty() && code.glsl_es_storage[0]) return code.glsl_es_storage;
        return code.glsl_es;
    }
    std::uint32_t max_uniform_block_size() const { return max_uniform_block_size_; }
    std::uint32_t max_texture_size() const { return max_texture_size_; }
    GLuint shader_data_texture(int slot) const { return shader_data_texs_[slot]; }
    GLuint shader_data_ubo() const { return shader_data_ubo_; }
    GLuint push_ubo() const { return push_ubo_; }
    GLuint shader_data_sampler() const { return shader_data_sampler_; }
    static constexpr int shader_data_slots() { return kShaderDataSlots; }
    std::size_t push_capacity() const { return push_capacity_; }

    // Frame helpers used by the command list.
    void resolve_window();
    void draw_gamma_pass();
    void present(GLuint texture, std::uint32_t w, std::uint32_t h);
    void read_capture(GLuint fbo, std::uint32_t w, std::uint32_t h);

private:
    void query_capabilities();
    void ensure_window_resources(std::uint32_t w, std::uint32_t h, std::uint32_t samples);
    void destroy_window_resources();
    void ensure_gamma_resources(std::uint32_t w, std::uint32_t h);
    void destroy_gamma_resources();
    void ensure_present_resources();
    void log_first_frame_readback(const char* label, GLuint fbo, std::uint32_t w, std::uint32_t h);
    void log_window_surface();
    std::pair<std::uint32_t, std::uint32_t> egl_surface_size() const;
    void create_shader_data_resources();
    void destroy_shader_data_resources();

    platform::GlesContext context_;
    DeviceInfo info_;
    GlesCommandList list_;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::uint32_t frame_w_ = 0;   // The Resolution choice's frame width (0: the surface's own).
    std::uint32_t frame_h_ = 0;   // Its height (the device corrects it to the surface's aspect).
    std::uint32_t surface_w_ = 0; // The EGL surface's own size (the present stretches over it).
    std::uint32_t surface_h_ = 0;
    std::uint32_t wanted_samples_ = 1;
    std::uint32_t window_samples_ = 1;
    bool float_targets_ = false;
    bool allow_static_world_ = false;
    float output_gamma_ = 1.0f;
    bool gamma_frame_ = false;
    bool capture_requested_ = false;
    std::optional<CapturedImage> captured_;
    std::vector<std::uint8_t> readback_;

    // Capabilities.
    bool has_bgra_ = false;
    bool has_color_buffer_float_ = false;
    bool has_s3tc_ = false;
    bool has_astc_ldr_ = false;
    bool has_anisotropic_ = false;
    std::uint32_t max_texture_units_ = 0;
    std::uint32_t max_samples_ = 1;
    std::uint32_t max_texture_size_ = 0;
    std::int32_t major_version_ = 3;
    std::int32_t minor_version_ = 0;
    std::uint32_t max_uniform_block_size_ = 0;
    float max_anisotropy_ = 1.0f;
    std::size_t uniform_align_ = 256;

    // Window FBOs (the offscreen target the frame is drawn into).
    GLuint window_color_tex_ = 0;
    GLuint window_resolve_fbo_ = 0;
    GLuint window_depth_rb_ = 0;
    GLuint window_msaa_fbo_ = 0;
    GLuint window_msaa_color_rb_ = 0;
    GLuint window_msaa_depth_rb_ = 0;
    std::uint32_t window_target_width_ = 0;
    std::uint32_t window_target_height_ = 0;

    // Output gamma pass.
    std::unique_ptr<Pipeline> gamma_pipeline_;
    std::unique_ptr<Sampler> gamma_sampler_;
    GLuint gamma_color_tex_ = 0;
    GLuint gamma_fbo_ = 0;

    // Final copy of the offscreen frame onto the default framebuffer.
    std::unique_ptr<Pipeline> present_pipeline_;
    std::unique_ptr<Sampler> present_sampler_;

    // The shader data ring: kShaderDataSlots textures, each holding one
    // draw's block at texel 0 (kMaxShaderDataSize is 256 KB: 16 rows of 1024
    // RGBA32UI texels). Block k goes to slot k % slots, so a slot is
    // rewritten only kShaderDataSlots placements later — deep enough that
    // recording runs ahead of the GPU instead of every draw's upload waiting
    // for the draws still reading the texture, which serialized the phone's
    // frames at ~1 ms a draw (Mali stalls a texture update against the
    // pending draws that read it). The depth is also the ref validity: a
    // renderer that places a block and binds it again later (the characters
    // bind one body's block across its decals) must reach it within
    // kShaderDataSlots placements, which the renderers' place-then-draw
    // pattern stays well inside. The block start is always texel 0, so one
    // constant UBO tells every shader where its block begins.
    static constexpr int kShaderDataSlots = 64;
    std::size_t storage_align_ = 0;
    // One outstanding sample. Read only after availability, never wait for the GPU.
    struct GpuTimer {
        void (*generate)(GLsizei, GLuint*) = nullptr;
        void (*destroy)(GLsizei, const GLuint*) = nullptr;
        void (*begin)(GLenum, GLuint) = nullptr;
        void (*end)(GLenum) = nullptr;
        void (*get)(GLuint, GLenum, GLuint*) = nullptr;
        void (*result)(GLuint, GLenum, GLuint64*) = nullptr;
        GLuint id = 0;
        std::uint64_t frame = 0;
        bool active = false;
        std::uint64_t disjoint_epoch = 0;
        std::uint64_t frame_disjoint_epoch = 0;
        static constexpr GLenum elapsed = 0x88BF, disjoint = 0x8FBB;
        GLint check_disjoint() {
            GLint invalid = 0;
            glGetIntegerv(disjoint, &invalid);
            if (invalid) ++disjoint_epoch;
            return invalid;
        }
        void init() {
            using platform::GlesContext;
            generate = reinterpret_cast<decltype(generate)>(GlesContext::load("glGenQueriesEXT"));
            destroy = reinterpret_cast<decltype(destroy)>(GlesContext::load("glDeleteQueriesEXT"));
            begin = reinterpret_cast<decltype(begin)>(GlesContext::load("glBeginQueryEXT"));
            end = reinterpret_cast<decltype(end)>(GlesContext::load("glEndQueryEXT"));
            get = reinterpret_cast<decltype(get)>(GlesContext::load("glGetQueryObjectuivEXT"));
            result = reinterpret_cast<decltype(result)>(GlesContext::load("glGetQueryObjectui64vEXT"));
            if (generate && destroy && begin && end && get && result) generate(1, &id);
        }
        void sample(std::uint64_t current) {
            if (!id) return;
            GLint invalid = 0;
            if (frame && current >= frame + 3) {
                GLuint ready = 0;
                get(id, GL_QUERY_RESULT_AVAILABLE, &ready);
                if (!ready) return;
                GLuint64 ns = 0;
                result(id, GL_QUERY_RESULT, &ns);
                invalid = check_disjoint();
                if (!invalid && frame_disjoint_epoch == disjoint_epoch)
                    std::cout << "gles: gpu frame=" << frame << " elapsed_ms=" << ns / 1e6 << '\n';
                frame = 0;
            }
            if (!frame && current % 60 == 0) {
                invalid = check_disjoint();
                frame_disjoint_epoch = disjoint_epoch;
                begin(elapsed, id);
                frame = current;
                active = true;
            }
        }
    } gpu_timer_;
    // Timestamp checkpoints do not nest elapsed queries or wait for results.
    // One bounded sample in flight, every 300 frames; no explicit flush/finish.
    struct GpuPassTimer {
        static constexpr std::size_t capacity = 96;
        void (*counter)(GLuint, GLenum) = nullptr;
        std::array<GLuint, capacity> ids{};
        std::array<std::string, capacity> labels{};
        std::size_t count = 0;
        std::uint64_t frame = 0;
        std::uint64_t disjoint_epoch = 0;
        bool active = false;
        static constexpr GLenum timestamp = 0x8E28;
        void init(GpuTimer& timer) {
            if (!timer.id) return;
            using platform::GlesContext;
            counter = reinterpret_cast<decltype(counter)>(GlesContext::load("glQueryCounterEXT"));
            auto query = reinterpret_cast<void (*)(GLenum, GLenum, GLint*)>(GlesContext::load("glGetQueryivEXT"));
            GLint bits = 0;
            if (counter && query) query(timestamp, 0x8864 /* GL_QUERY_COUNTER_BITS_EXT */, &bits);
            if (bits <= 0) { counter = nullptr; return; }
            timer.generate(static_cast<GLsizei>(capacity), ids.data());
        }
        void mark(const char* label) {
            if (!active || count == capacity) return;
            labels[count] = label;
            counter(ids[count++], timestamp);
        }
        void sample(GpuTimer& timer, std::uint64_t current) {
            if (!counter) return;
            if (frame && current >= frame + 3) {
                GLuint ready = 0;
                timer.get(ids[count - 1], GL_QUERY_RESULT_AVAILABLE, &ready);
                if (!ready) return;
                timer.check_disjoint();
                std::array<GLuint64, capacity> times{};
                for (std::size_t i = 0; i < count; ++i) timer.result(ids[i], GL_QUERY_RESULT, &times[i]);
                timer.check_disjoint();
                if (disjoint_epoch == timer.disjoint_epoch) {
                    for (std::size_t i = 1; i < count; ++i) {
                        if (times[i] >= times[i - 1])
                            std::cout << "gles: gpu pass frame=" << frame << " label=" << labels[i]
                                      << " elapsed_ms=" << (times[i] - times[i - 1]) / 1e6 << '\n';
                    }
                }
                frame = 0;
                count = 0;
            }
            if (!frame && current % 300 == 0) {
                timer.check_disjoint();
                disjoint_epoch = timer.disjoint_epoch;
                frame = current;
                active = true;
                mark("frame begin");
            }
        }
    } gpu_pass_timer_;
    friend class GlesCommandList;
    static constexpr std::uint32_t kShaderDataRows = 16; // 1024 texels x 16 B x 16 rows = 256 KB.
    std::array<GLuint, kShaderDataSlots> shader_data_texs_{};
    GLuint shader_data_ubo_ = 0;
    GLuint shader_data_sampler_ = 0;

    // Per-frame push-constant UBO ring.
    GLuint push_ubo_ = 0;
    std::size_t push_capacity_ = 0;

    std::uint64_t frames_ = 0;
    double frame_ms_ = 0;
    double total_ms_ = 0;
    std::uint64_t texture_creations_ = 0;
    std::uint64_t texture_estimated_bytes_ = 0;
    std::uint64_t texture_updates_ = 0, texture_update_bytes_ = 0;
    bool first_begin_logged_ = false;
};

GlesRenderTarget::GlesRenderTarget(GlesDevice& device, std::uint32_t width, std::uint32_t height,
                                   std::uint32_t samples, bool sampled_depth, Format format)
    : device_(device), width_(width), height_(height), samples_(std::max(1u, samples)) {
    if (width == 0 || height == 0) {
        fail("bad render target size");
    }
    if (format != Format::Undefined && format != Format::RGBA16_Float) {
        fail("render targets are in the window's format or RGBA16_Float");
    }
    format_ = format;
    if (format_ == Format::RGBA16_Float && !device_.has_color_buffer_float()) {
        std::cout << "gles: RGBA16_Float render targets need GL_EXT_color_buffer_float; using RGBA8\n";
        format_ = Format::Undefined;
    }
    if (format_ == Format::Undefined) {
        format_ = Format::RGBA8_UNorm;
    }
    const GlFormat glf = gl_format(format_, device_.has_bgra());
    if (!check_gl("before render target creation")) fail("GL error before render target creation");

    GLint prev_fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    GLint prev_tex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);
    GLint prev_rb = 0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &prev_rb);

    // Color texture (the one texture() returns and shaders sample).
    GLuint color_id = 0;
    glGenTextures(1, &color_id);
    glBindTexture(GL_TEXTURE_2D, color_id);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(glf.internal), static_cast<GLsizei>(width),
                 static_cast<GLsizei>(height), 0, glf.format, glf.type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    TextureDesc color_desc{width, height, 1, format_};
    color_ = std::make_unique<GlesTexture>(color_desc, color_id);

    if (sampled_depth) {
        GLuint depth_id = 0;
        glGenTextures(1, &depth_id);
        glBindTexture(GL_TEXTURE_2D, depth_id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, static_cast<GLsizei>(width),
                     static_cast<GLsizei>(height), 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        TextureDesc depth_desc{width, height, 1, Format::D32_Float};
        depth_tex_ = std::make_unique<GlesTexture>(depth_desc, depth_id);
    }

    // Single-sample FBO: the color texture, and the depth texture or a
    // renderbuffer. With MSAA this is the resolve target.
    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_id, 0);
    const GLenum draw_buffer = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &draw_buffer);
    if (depth_tex_) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_tex_->id(), 0);
    } else {
        glGenRenderbuffers(1, &depth_rb_);
        glBindRenderbuffer(GL_RENDERBUFFER, depth_rb_);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, static_cast<GLsizei>(width),
                              static_cast<GLsizei>(height));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_rb_);
    }
    check_fbo("render target FBO");

    if (samples_ > 1) {
        glGenFramebuffers(1, &msaa_fbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, msaa_fbo_);
        glGenRenderbuffers(1, &msaa_color_rb_);
        glBindRenderbuffer(GL_RENDERBUFFER, msaa_color_rb_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, static_cast<GLsizei>(samples_), glf.internal,
                                         static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msaa_color_rb_);
        glDrawBuffers(1, &draw_buffer);
        glGenRenderbuffers(1, &msaa_depth_rb_);
        glBindRenderbuffer(GL_RENDERBUFFER, msaa_depth_rb_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, static_cast<GLsizei>(samples_), GL_DEPTH_COMPONENT32F,
                                         static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msaa_depth_rb_);
        check_fbo("multisampled render target FBO");
    }

    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(prev_rb));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev_tex));
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev_fbo));

    // Starts black and far (reversed depth: 0 is far).
    clear_fbo(fbo_, true, true);
    if (msaa_fbo_) {
        clear_fbo(msaa_fbo_, true, true);
    }
    if (!check_gl("render target setup and initial clear")) {
        std::cerr << "gles: target=" << width << 'x' << height << " samples=" << samples_ << '\n';
        fail("render target initialization failed");
    }
}

GlesRenderTarget::~GlesRenderTarget() {
    if (msaa_fbo_) glDeleteFramebuffers(1, &msaa_fbo_);
    if (msaa_color_rb_) glDeleteRenderbuffers(1, &msaa_color_rb_);
    if (msaa_depth_rb_) glDeleteRenderbuffers(1, &msaa_depth_rb_);
    if (fbo_) glDeleteFramebuffers(1, &fbo_);
    if (depth_rb_) glDeleteRenderbuffers(1, &depth_rb_);
    // color_ and depth_tex_ delete their textures.
}

GlesPipeline::GlesPipeline(GlesDevice& device, const PipelineDesc& desc) : device_(device), desc_(desc) {
    // HLSL push-constant matrices are emitted as row-major UBO members by
    // SPIRV-Cross, while the renderers pass GLM matrices (column-major bytes).
    // Their first push-constant member is the view-projection matrix. Record
    // that layout so push_constants() can transpose just that first 64 bytes.
    const auto vertex = device_.source(desc.vertex);
    const std::string_view vertex_source(vertex.data(), vertex.size());
    row_major_push_matrix_ = vertex_source.find("layout(row_major) mat4 ") != std::string_view::npos;
    if (desc.texture_count + 1 > device_.max_texture_units()) {
        fail("pipeline needs more texture units than the device has");
    }
    if (desc.push_constant_size > device_.max_uniform_block_size()) {
        fail("push constants larger than the device's uniform block limit");
    }
    if (desc.vertex.glsl_es.empty() || desc.vertex.glsl_es[0] == '\0' ||
        desc.pixel.glsl_es.empty() || desc.pixel.glsl_es[0] == '\0') {
        fail("pipeline shader has no GLSL ES (was the build made without the GLES backend?)");
    }
    es_version_ = std::max(desc.vertex.glsl_es_version, desc.pixel.glsl_es_version);
    if (es_version_ > 300 && !device_.has_gles_31()) {
        fail("pipeline needs ESSL 3.10 (GLES 3.1), which this device does not have");
    }
    GLint prev_vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prev_vao);
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    const std::string vs_source = with_defines(vertex, {});
    vs_ = compile_shader(GL_VERTEX_SHADER, vs_source, "vertex");
    glBindVertexArray(static_cast<GLuint>(prev_vao));
}

GlesPipeline::~GlesPipeline() {
    for (auto& row : programs_) {
        for (GLuint& p : row) {
            if (p) glDeleteProgram(p);
        }
    }
    for (auto& row : fs_) {
        for (GLuint& s : row) {
            if (s) glDeleteShader(s);
        }
    }
    if (vs_) glDeleteShader(vs_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
}

GLuint GlesPipeline::program(bool alpha_to_coverage, bool float_target) const {
    const int a = alpha_to_coverage ? 1 : 0;
    const int f = float_target ? 1 : 0;
    if (programs_[a][f]) {
        return programs_[a][f];
    }
    std::vector<std::string> defines;
    if (alpha_to_coverage) defines.emplace_back("#define SPIRV_CROSS_CONSTANT_ID_0 true");
    if (float_target) defines.emplace_back("#define SPIRV_CROSS_CONSTANT_ID_1 true");
    const std::string fs_source = with_defines(device_.source(desc_.pixel), defines);
    const GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_source, "pixel");
    const GLuint prog = glCreateProgram();
    glAttachShader(prog, vs_);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        GLint log_len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &log_len);
        std::string log(static_cast<std::size_t>(std::max(log_len, 1)), '\0');
        glGetProgramInfoLog(prog, log_len, nullptr, log.data());
        glDeleteProgram(prog);
        glDeleteShader(fs);
        std::cout << "gles: program link failed:\n" << log << "\n";
        fail("program link failed");
    }
    glDeleteShader(fs);

    // Bind uniform blocks by name: the shader data block is binding 1, the
    // push-constant block (whatever its struct is called) is binding 0.
    glUseProgram(prog);
    GLint block_count = 0;
    glGetProgramiv(prog, GL_ACTIVE_UNIFORM_BLOCKS, &block_count);
    for (GLint i = 0; i < block_count; ++i) {
        char name[256] = {};
        GLsizei len = 0;
        glGetActiveUniformBlockName(prog, static_cast<GLuint>(i), sizeof(name), &len, name);
        const GLuint binding = std::strcmp(name, "openbl_shader_data_block") == 0 ? 1u : 0u;
        glUniformBlockBinding(prog, static_cast<GLuint>(i), binding);
    }
    // Set every sampler uniform to the texture unit its image was bound to
    // (the SPIR-V binding, inherited by the combined sampler).
    GLint uniform_count = 0;
    glGetProgramiv(prog, GL_ACTIVE_UNIFORMS, &uniform_count);
    for (GLint i = 0; i < uniform_count; ++i) {
        char name[256] = {};
        GLsizei len = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(prog, static_cast<GLuint>(i), sizeof(name), &len, &size, &type, name);
        const bool is_sampler =
            type == GL_SAMPLER_2D || type == GL_SAMPLER_CUBE || type == GL_SAMPLER_3D ||
            type == GL_SAMPLER_2D_ARRAY || type == GL_SAMPLER_2D_SHADOW || type == GL_SAMPLER_CUBE_SHADOW ||
            type == GL_SAMPLER_2D_ARRAY_SHADOW || type == GL_INT_SAMPLER_2D || type == GL_INT_SAMPLER_CUBE ||
            type == GL_INT_SAMPLER_3D || type == GL_INT_SAMPLER_2D_ARRAY || type == GL_UNSIGNED_INT_SAMPLER_2D ||
            type == GL_UNSIGNED_INT_SAMPLER_CUBE || type == GL_UNSIGNED_INT_SAMPLER_3D ||
            type == GL_UNSIGNED_INT_SAMPLER_2D_ARRAY;
        if (!is_sampler) {
            continue;
        }
        std::string_view view(name);
        if (view.size() > 3 && view.substr(view.size() - 3) == "[0]") {
            view = view.substr(0, view.size() - 3);
        }
        std::optional<std::uint32_t> unit = unit_for_sampler(view, desc_.vertex.glsl_es_images);
        if (!unit) {
            unit = unit_for_sampler(view, desc_.pixel.glsl_es_images);
        }
        if (!unit) {
            std::cout << "gles: no texture unit for sampler " << view << "\n";
            continue;
        }
        const GLint loc = glGetUniformLocation(prog, std::string(view).c_str());
        if (loc >= 0) {
            glUniform1i(loc, static_cast<GLint>(*unit));
        }
    }
    glUseProgram(0);
    programs_[a][f] = prog;
    return prog;
}

GlesDevice::GlesDevice(platform::Window& window, const GlesOptions& options) : context_(window), list_(*this) {
    info_.backend = "OpenGL ES";
    info_.adapter = str_or_none(glGetString(GL_RENDERER));
    std::cout << "gles: context made on " << window.framebuffer_size().first << "x"
              << window.framebuffer_size().second << " pixels\n";
    log_string("GL_VERSION", GL_VERSION);
    log_string("GL_VENDOR", GL_VENDOR);
    log_string("GL_RENDERER", GL_RENDERER);
    log_string("GL_SHADING_LANGUAGE_VERSION", GL_SHADING_LANGUAGE_VERSION);
    query_capabilities();
    // Limit the extra program to the measured driver family and data path.
    allow_static_world_ = options.allow_static_world && storage_align_ && info_.adapter.starts_with("Mali-G52");
    std::cout << "gles: static world shader allowed=" << allow_static_world_ << '\n';
    check_gl("after the context");
    context_.set_swap_interval(options.vsync ? 1 : 0);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL); // Reversed depth: the nearer wins (rhi.hpp:150).
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    create_shader_data_resources();
    glGenBuffers(1, &push_ubo_);
    // 2048 typical 256-byte records. upload_push orphans on wrap.
    push_capacity_ = 512 * 1024;
    glBindBuffer(GL_UNIFORM_BUFFER, push_ubo_);
    glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(push_capacity_), nullptr, GL_STREAM_DRAW);
    if (!check_gl("initial push buffer")) fail("push buffer allocation failed");
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

GlesDevice::~GlesDevice() {
    if (gpu_timer_.active) gpu_timer_.end(GpuTimer::elapsed);
    if (gpu_timer_.id) gpu_timer_.destroy(1, &gpu_timer_.id);
    if (gpu_pass_timer_.counter)
        gpu_timer_.destroy(static_cast<GLsizei>(GpuPassTimer::capacity), gpu_pass_timer_.ids.data());
    glFinish();
    gamma_pipeline_.reset();
    gamma_sampler_.reset();
    present_pipeline_.reset();
    present_sampler_.reset();
    destroy_gamma_resources();
    destroy_window_resources();
    destroy_shader_data_resources();
    if (push_ubo_) glDeleteBuffers(1, &push_ubo_);
}

void GlesDevice::query_capabilities() {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    std::vector<std::string> names;
    names.reserve(count > 0 ? static_cast<std::size_t>(count) : 0);
    for (GLint i = 0; i < count; ++i) {
        names.emplace_back(str_or_none(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i))));
    }
    std::cout << "gles: " << names.size() << " extensions\n";
    for (const std::string& n : names) {
        std::cout << "gles ext: " << n << "\n";
    }
    const auto has = [&names](const char* name) {
        return std::find(names.begin(), names.end(), name) != names.end();
    };
    has_bgra_ = has("GL_EXT_texture_format_BGRA8888");
    has_color_buffer_float_ = has("GL_EXT_color_buffer_float") || has("GL_EXT_color_buffer_half_float");
    has_s3tc_ = has("GL_EXT_texture_compression_s3tc");
    has_astc_ldr_ = has("GL_KHR_texture_compression_astc_ldr") || has("GL_OES_texture_compression_astc");
    has_anisotropic_ = has("GL_EXT_texture_filter_anisotropic");
    if (has("GL_KHR_debug")) {
        auto install = reinterpret_cast<PFNGLDEBUGMESSAGECALLBACKPROC>(
            platform::GlesContext::load("glDebugMessageCallbackKHR"));
        if (install) {
            glEnable(GL_DEBUG_OUTPUT);
            install([](GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
                       const GLchar* message, const void*) {
                if (type == GL_DEBUG_TYPE_ERROR || severity == GL_DEBUG_SEVERITY_HIGH) {
                    const std::lock_guard lock(driver_message_mutex);
                    std::snprintf(driver_message, sizeof(driver_message), "gles driver: source=0x%x type=0x%x id=%u %.*s",
                                  source, type, id, static_cast<int>(length), message);
                }
            }, nullptr);
            check_gl("driver diagnostics setup");
        }
    }
    if (has("GL_EXT_disjoint_timer_query")) {
        gpu_timer_.init();
        gpu_pass_timer_.init(gpu_timer_);
    }
    std::cout << "gles has GL_EXT_texture_format_BGRA8888: " << (has_bgra_ ? "yes" : "no") << "\n";
    std::cout << "gles has GL_EXT_color_buffer_float: " << (has_color_buffer_float_ ? "yes" : "no") << "\n";
    std::cout << "gles has GL_EXT_texture_compression_s3tc: " << (has_s3tc_ ? "yes" : "no") << "\n";
    std::cout << "gles has ASTC LDR: " << (has_astc_ldr_ ? "yes" : "no") << "\n";
    std::cout << "gles has GL_EXT_texture_filter_anisotropic: " << (has_anisotropic_ ? "yes" : "no") << "\n";

    GLint v = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &v);
    max_texture_units_ = static_cast<std::uint32_t>(std::max(v, 0));
    glGetIntegerv(GL_MAX_SAMPLES, &v);
    max_samples_ = static_cast<std::uint32_t>(std::clamp(v, 1, 8));
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &v);
    max_texture_size_ = static_cast<std::uint32_t>(std::max(v, 0));
    glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &v);
    max_uniform_block_size_ = static_cast<std::uint32_t>(std::max(v, 0));
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &v);
    uniform_align_ = std::max<std::size_t>(256, static_cast<std::size_t>(std::max(v, 0)));
    if (has_anisotropic_) {
        GLfloat f = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &f);
        max_anisotropy_ = std::max(f, 1.0f);
    }
    std::cout << "gles limit MAX_TEXTURE_IMAGE_UNITS = " << max_texture_units_ << "\n";
    std::cout << "gles limit MAX_SAMPLES = " << max_samples_ << "\n";
    std::cout << "gles limit MAX_TEXTURE_SIZE = " << max_texture_size_ << "\n";
    std::cout << "gles limit MAX_UNIFORM_BLOCK_SIZE = " << max_uniform_block_size_ << "\n";
    std::cout << "gles limit UNIFORM_BUFFER_OFFSET_ALIGNMENT = " << uniform_align_ << "\n";
    std::cout << "gles limit MAX_TEXTURE_MAX_ANISOTROPY_EXT = " << max_anisotropy_ << "\n";
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    major_version_ = major;
    minor_version_ = minor;
    // Mali-G52 r32 reports zero vertex SSBOs despite GLES 3.2. Buffer
    // textures read the same uint4 records in both stages via texture unit 0.
    if (has_gles_31() && has("GL_EXT_texture_buffer")) {
        texture_range = reinterpret_cast<decltype(texture_range)>(platform::GlesContext::load("glTexBufferRangeEXT"));
        GLint alignment = 0, texels = 0;
        glGetIntegerv(GL_TEXTURE_BUFFER_OFFSET_ALIGNMENT, &alignment);
        glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &texels);
        if (texture_range && alignment > 0 && texels >= static_cast<GLint>(kMaxShaderDataSize / 16))
            storage_align_ = static_cast<std::size_t>(std::max(16, alignment));
    }
    std::cout << "gles: shader data path=" << (storage_align_ ? "texture_buffer" : "texture")
              << " alignment=" << storage_align_ << '\n';
    info_.backend = "OpenGL ES " + std::to_string(major) + "." + std::to_string(minor);
}

bool GlesDevice::supports_format(Format format) const {
    switch (format) {
    case Format::BC1_UNorm:
    case Format::BC1_sRGB:
    case Format::BC2_UNorm:
    case Format::BC2_sRGB:
    case Format::BC3_UNorm:
    case Format::BC3_sRGB:
        return has_s3tc_;
    case Format::ASTC_4x4_UNorm:
        return has_astc_ldr_;
    case Format::Undefined:
        return false;
    default:
        return true;
    }
}

std::unique_ptr<Buffer> GlesDevice::create_buffer(const BufferDesc& desc, std::span<const std::byte> data) {
    if (desc.size == 0 || data.size() > desc.size) {
        fail("bad buffer size");
    }
    if (!check_gl("before geometry buffer name")) fail("earlier GL error before geometry creation");
    GLuint id = 0;
    glGenBuffers(1, &id);
    if (!check_gl("glGenBuffers geometry") || !id) fail("geometry buffer name unavailable");
    const GLenum target = desc.usage == BufferUsage::Vertex ? GL_ARRAY_BUFFER : GL_ELEMENT_ARRAY_BUFFER;
    GLint prev_vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prev_vao);
    if (desc.usage == BufferUsage::Index) {
        glBindVertexArray(0); // element binding is VAO state; keep pipeline VAOs untouched
    }
    GLint prev = 0;
    glGetIntegerv(target == GL_ARRAY_BUFFER ? GL_ARRAY_BUFFER_BINDING : GL_ELEMENT_ARRAY_BUFFER_BINDING, &prev);
    glBindBuffer(target, id);
    if (!check_gl("geometry buffer bind")) fail("geometry buffer bind failed");
    // Full immutable geometry needs only one driver call. A partial source
    // must never be passed to glBufferData with the larger destination size.
    const bool full = data.size() == desc.size;
    glBufferData(target, static_cast<GLsizeiptr>(desc.size), full ? data.data() : nullptr, GL_STATIC_DRAW);
    if (!check_gl("geometry buffer allocation")) {
        std::cerr << "gles: geometry target=" << target << " bytes=" << desc.size << '\n';
        glDeleteBuffers(1, &id);
        fail("geometry buffer allocation failed");
    }
    if (!full && !data.empty()) {
        glBufferSubData(target, 0, static_cast<GLsizeiptr>(data.size()), data.data());
        if (!check_gl("partial geometry upload")) fail("partial geometry upload failed");
    }
    glBindBuffer(target, static_cast<GLuint>(prev));
    if (desc.usage == BufferUsage::Index) {
        glBindVertexArray(static_cast<GLuint>(prev_vao));
    }
    return std::make_unique<GlesBuffer>(id, desc.size, desc.usage);
}

std::unique_ptr<Texture> GlesDevice::create_texture(const TextureDesc& desc,
                                                    std::span<const std::span<const std::byte>> mips) {
    if (desc.width == 0 || desc.height == 0 || desc.mip_levels == 0 || mips.size() > desc.mip_levels) {
        fail("bad texture description");
    }
    if (desc.cube && desc.width != desc.height) {
        fail("cube map faces must be square");
    }
    if (format_is_block_compressed(desc.format) && !supports_format(desc.format)) {
        fail("this device has no support for this compressed texture format (Device::supports_format)");
    }
    const GlFormat glf = gl_format(desc.format, has_bgra_);
    const bool convert_bgra = (desc.format == Format::BGRA8_UNorm && !has_bgra_) || desc.format == Format::BGRA8_sRGB;
    const GLenum target = desc.cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
    const std::uint32_t faces = desc.cube ? 6 : 1;
    const std::uint64_t estimated_bytes = estimated_texture_bytes(desc);
    ++texture_creations_;
    if (std::numeric_limits<std::uint64_t>::max() - texture_estimated_bytes_ < estimated_bytes) {
        texture_estimated_bytes_ = std::numeric_limits<std::uint64_t>::max();
    } else {
        texture_estimated_bytes_ += estimated_bytes;
    }
    std::cout << "gles: texture allocation #" << texture_creations_ << " " << desc.width << "x" << desc.height
              << " mips=" << desc.mip_levels << " faces=" << faces << " format=" << format_name(desc.format)
              << " estimated_bytes=" << estimated_bytes << " cumulative_estimated_bytes="
              << texture_estimated_bytes_ << "\n";
    std::cout.flush();

    GLuint id = 0;
    glGenTextures(1, &id);
    {
        TextureBindingGuard guard(target);
        glBindTexture(target, id);
        std::vector<std::uint8_t> converted;
        for (std::uint32_t m = 0; m < desc.mip_levels; ++m) {
            const std::uint32_t w = std::max(1u, desc.width >> m);
            const std::uint32_t h = std::max(1u, desc.height >> m);
            const std::size_t face_size = format_image_size(desc.format, w, h);
            const bool has_data = m < mips.size();
            if (has_data && mips[m].size() < face_size * faces) {
                fail("texture mip data too small");
            }
            for (std::uint32_t f = 0; f < faces; ++f) {
                const GLenum face_target = desc.cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + f : GL_TEXTURE_2D;
                const std::byte* src = has_data ? mips[m].data() + face_size * f : nullptr;
                if (has_data && convert_bgra) {
                    const std::size_t pixels = std::size_t{w} * h;
                    converted.resize(pixels * 4);
                    const auto* in = reinterpret_cast<const std::uint8_t*>(src);
                    for (std::size_t i = 0; i < pixels; ++i) {
                        converted[i * 4 + 0] = in[i * 4 + 2];
                        converted[i * 4 + 1] = in[i * 4 + 1];
                        converted[i * 4 + 2] = in[i * 4 + 0];
                        converted[i * 4 + 3] = in[i * 4 + 3];
                    }
                    src = reinterpret_cast<const std::byte*>(converted.data());
                }
                if (glf.compressed) {
                    glCompressedTexImage2D(face_target, static_cast<GLint>(m), glf.internal, static_cast<GLsizei>(w),
                                           static_cast<GLsizei>(h), 0, static_cast<GLsizei>(face_size), src);
                } else {
                    glTexImage2D(face_target, static_cast<GLint>(m), static_cast<GLint>(glf.internal),
                                 static_cast<GLsizei>(w), static_cast<GLsizei>(h), 0, glf.format, glf.type, src);
                }
            }
        }
        glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(desc.mip_levels) - 1);
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER,
                        desc.mip_levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_REPEAT);
        if (desc.cube) {
            glTexParameteri(target, GL_TEXTURE_WRAP_R, GL_REPEAT);
        }
    }
    check_gl("create_texture");
    return std::make_unique<GlesTexture>(desc, id);
}

bool GlesDevice::update_texture(const Texture& texture, std::span<const std::byte> pixels) {
    const auto& t = static_cast<const GlesTexture&>(texture);
    const TextureDesc& desc = t.desc();
    if (desc.cube || desc.mip_levels != 1 || desc.format != Format::RGBA8_UNorm ||
        desc.width == 0 || desc.height == 0 || pixels.size() < format_image_size(desc.format, desc.width, desc.height)) {
        return false;
    }
    TextureBindingGuard guard(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id());
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(desc.width), static_cast<GLsizei>(desc.height),
                    GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    check_gl("update_texture");
    ++texture_updates_;
    texture_update_bytes_ += pixels.size();
    return true;
}

bool GlesDevice::update_texture_region(const Texture& texture, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                                       std::uint32_t height, std::span<const std::byte> pixels) {
    const auto& t = static_cast<const GlesTexture&>(texture);
    const TextureDesc& desc = t.desc();
    if (desc.cube || desc.mip_levels != 1 || desc.format != Format::RGBA8_UNorm || width == 0 || height == 0 ||
        x > desc.width || y > desc.height || width > desc.width - x || height > desc.height - y ||
        pixels.size() < static_cast<std::size_t>(width) * height * 4) {
        return false;
    }
    TextureBindingGuard guard(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id());
    glTexSubImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(x), static_cast<GLint>(y), static_cast<GLsizei>(width),
                    static_cast<GLsizei>(height), GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    check_gl("update_texture_region");
    ++texture_updates_;
    texture_update_bytes_ += static_cast<std::size_t>(width) * height * 4;
    return true;
}

std::unique_ptr<Sampler> GlesDevice::create_sampler(const SamplerDesc& desc) {
    GLuint id = 0;
    glGenSamplers(1, &id);
    const GLint mag = desc.filter == Filter::Linear ? GL_LINEAR : GL_NEAREST;
    const GLint min = desc.filter == Filter::Linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST;
    glSamplerParameteri(id, GL_TEXTURE_MAG_FILTER, mag);
    glSamplerParameteri(id, GL_TEXTURE_MIN_FILTER, min);
    const GLint wrap = desc.address == AddressMode::Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glSamplerParameteri(id, GL_TEXTURE_WRAP_S, wrap);
    glSamplerParameteri(id, GL_TEXTURE_WRAP_T, wrap);
    glSamplerParameteri(id, GL_TEXTURE_WRAP_R, wrap);
    if (has_anisotropic_ && desc.max_anisotropy > 1.0f) {
        glSamplerParameterf(id, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(desc.max_anisotropy, max_anisotropy_));
    }
    return std::make_unique<GlesSampler>(id);
}

std::unique_ptr<RenderTarget> GlesDevice::create_render_target(std::uint32_t width, std::uint32_t height,
                                                               std::uint32_t samples, bool sampled_depth,
                                                               Format format) {
    const std::uint32_t s = std::clamp(samples == 0 ? 1u : samples, 1u, max_samples_);
    return std::make_unique<GlesRenderTarget>(*this, width, height, s, sampled_depth, format);
}

std::unique_ptr<Pipeline> GlesDevice::create_pipeline(const PipelineDesc& desc) {
    auto pipeline = std::make_unique<GlesPipeline>(*this, desc);
    pipeline->program(false, false); // Compile the base variant now, so errors name the pipeline.
    if (float_targets_) {
        pipeline->program(false, true);
    }
    return pipeline;
}

std::unique_ptr<Pipeline> GlesDevice::create_static_world_pipeline(const PipelineDesc& desc) {
    if (!allow_static_world_ || wanted_samples_ != 1 || desc.pixel.glsl_es_storage.empty() ||
        !desc.pixel.glsl_es_storage.front()) {
        return {};
    }
    if (!check_gl("before static world pipeline")) fail("GL error before static world pipeline");
    const auto start = std::chrono::steady_clock::now();
    auto pipeline = std::make_unique<GlesPipeline>(*this, desc);
    try {
        // The full program is already built. Warm both formats here so a
        // change of lighting or tone mapping cannot link this shader mid-draw.
        pipeline->program(false, false);
        if (has_color_buffer_float_) pipeline->program(false, true);
    } catch (const std::runtime_error& e) {
        // An optional shader rejected by the compiler can be left out. A
        // GL error (especially OOM) still fails the load with diagnostics.
        if (!check_gl("static world shader compilation")) throw;
        std::cout << "gles: using full world shader: " << e.what() << '\n';
        return {};
    }
    if (!check_gl("static world pipeline")) fail("GL error building static world pipeline");
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << "gles: static world shader ready in " << std::chrono::duration<double, std::milli>(elapsed).count()
              << " ms\n";
    return pipeline;
}

std::unique_ptr<BindGroup> GlesDevice::create_bind_group(const Pipeline& pipeline, const Sampler& sampler,
                                                         std::span<const Texture* const> textures) {
    const auto& p = static_cast<const GlesPipeline&>(pipeline);
    if (textures.size() != p.desc().texture_count) {
        fail("bind group texture count does not match the pipeline");
    }
    std::vector<const GlesTexture*> list;
    list.reserve(textures.size());
    for (const Texture* t : textures) {
        if (!t) {
            fail("bind group has a null texture");
        }
        list.push_back(&static_cast<const GlesTexture&>(*t));
    }
    return std::make_unique<GlesBindGroup>(std::move(list), &static_cast<const GlesSampler&>(sampler));
}

void GlesDevice::set_msaa(std::uint32_t samples) {
    wanted_samples_ = std::clamp(samples == 0 ? 1u : samples, 1u, max_samples_);
}

void GlesDevice::set_vsync(bool on) {
    std::cout << "gles: vsync " << (on ? "on" : "off") << " (EGL may still pace to the panel)\n";
    context_.set_swap_interval(on ? 1 : 0);
}

std::optional<CapturedImage> GlesDevice::take_capture() {
    if (!captured_) {
        return std::nullopt;
    }
    CapturedImage image = std::move(*captured_);
    captured_.reset();
    std::cout << "gles: captured " << image.width << "x" << image.height << "\n";
    return image;
}

void GlesDevice::create_shader_data_resources() {
    if (storage_align_) {
        // Reserve before loading map textures, not on the first scene draw.
        for (auto& bank : list_.pages_) list_.add_shader_page(bank);
        glBindBuffer(GL_TEXTURE_BUFFER, 0);
        std::cout << "gles: retained shader stores=" << list_.pages_.size()
                  << " bytes_each=" << list_.page_capacity << '\n';
        return;
    }
    // One 256 KB texture per ring slot (see the member note), plus the one
    // constant block-start UBO (every block begins at texel 0) and the
    // sampler the shaders read the data through.
    glGenTextures(kShaderDataSlots, shader_data_texs_.data());
    {
        TextureBindingGuard guard(GL_TEXTURE_2D);
        for (int slot = 0; slot < kShaderDataSlots; ++slot) {
            glBindTexture(GL_TEXTURE_2D, shader_data_texs_[slot]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32UI, 1024, static_cast<GLsizei>(kShaderDataRows), 0,
                         GL_RGBA_INTEGER, GL_UNSIGNED_INT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        }
    }
    glGenBuffers(1, &shader_data_ubo_);
    glBindBuffer(GL_UNIFORM_BUFFER, shader_data_ubo_);
    const std::uint32_t zero[4] = {0, 0, 0, 0};
    glBufferData(GL_UNIFORM_BUFFER, sizeof(zero), zero, GL_STATIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glGenSamplers(1, &shader_data_sampler_);
    glSamplerParameteri(shader_data_sampler_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(shader_data_sampler_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(shader_data_sampler_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(shader_data_sampler_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void GlesDevice::destroy_shader_data_resources() {
    for (auto fence : list_.shader_fences_) if (fence) glDeleteSync(fence);
    for (GLuint id : list_.views_) glDeleteTextures(1, &id);
    for (const auto& bank : list_.pages_)
        for (GLuint id : bank) glDeleteBuffers(1, &id);
    glDeleteTextures(kShaderDataSlots, shader_data_texs_.data());
    if (shader_data_ubo_) glDeleteBuffers(1, &shader_data_ubo_);
    if (shader_data_sampler_) glDeleteSamplers(1, &shader_data_sampler_);
    shader_data_texs_.fill(0);
    shader_data_ubo_ = shader_data_sampler_ = 0;
}

void GlesDevice::destroy_window_resources() {
    if (window_msaa_fbo_) glDeleteFramebuffers(1, &window_msaa_fbo_);
    if (window_msaa_color_rb_) glDeleteRenderbuffers(1, &window_msaa_color_rb_);
    if (window_msaa_depth_rb_) glDeleteRenderbuffers(1, &window_msaa_depth_rb_);
    if (window_resolve_fbo_) glDeleteFramebuffers(1, &window_resolve_fbo_);
    if (window_depth_rb_) glDeleteRenderbuffers(1, &window_depth_rb_);
    if (window_color_tex_) glDeleteTextures(1, &window_color_tex_);
    window_msaa_fbo_ = window_msaa_color_rb_ = window_msaa_depth_rb_ = 0;
    window_resolve_fbo_ = window_depth_rb_ = window_color_tex_ = 0;
    window_samples_ = 1;
    window_target_width_ = window_target_height_ = 0;
}

void GlesDevice::destroy_gamma_resources() {
    if (gamma_fbo_) glDeleteFramebuffers(1, &gamma_fbo_);
    if (gamma_color_tex_) glDeleteTextures(1, &gamma_color_tex_);
    gamma_fbo_ = gamma_color_tex_ = 0;
}

void GlesDevice::ensure_window_resources(std::uint32_t w, std::uint32_t h, std::uint32_t samples) {
    if (window_resolve_fbo_ && w == window_target_width_ && h == window_target_height_ &&
        samples == window_samples_) {
        return;
    }
    destroy_gamma_resources();
    destroy_window_resources();
    GLint prev_fbo = 0, prev_tex = 0, prev_rb = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &prev_rb);

    glGenTextures(1, &window_color_tex_);
    glBindTexture(GL_TEXTURE_2D, window_color_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(w), static_cast<GLsizei>(h), 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);

    glGenFramebuffers(1, &window_resolve_fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, window_resolve_fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, window_color_tex_, 0);
    const GLenum draw_buffer = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &draw_buffer);
    check_fbo("window resolve FBO");
    if (samples > 1) {
        glGenFramebuffers(1, &window_msaa_fbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, window_msaa_fbo_);
        glGenRenderbuffers(1, &window_msaa_color_rb_);
        glBindRenderbuffer(GL_RENDERBUFFER, window_msaa_color_rb_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, static_cast<GLsizei>(samples), GL_RGBA8,
                                         static_cast<GLsizei>(w), static_cast<GLsizei>(h));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, window_msaa_color_rb_);
        glDrawBuffers(1, &draw_buffer);
        glGenRenderbuffers(1, &window_msaa_depth_rb_);
        glBindRenderbuffer(GL_RENDERBUFFER, window_msaa_depth_rb_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, static_cast<GLsizei>(samples), GL_DEPTH_COMPONENT32F,
                                         static_cast<GLsizei>(w), static_cast<GLsizei>(h));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, window_msaa_depth_rb_);
        check_fbo("window multisampled FBO");
    } else {
        glGenRenderbuffers(1, &window_depth_rb_);
        glBindRenderbuffer(GL_RENDERBUFFER, window_depth_rb_);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, static_cast<GLsizei>(w),
                              static_cast<GLsizei>(h));
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, window_depth_rb_);
        check_fbo("window FBO");
    }
    window_samples_ = samples;
    window_target_width_ = w;
    window_target_height_ = h;
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(prev_rb));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev_tex));
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev_fbo));
}

void GlesDevice::ensure_gamma_resources(std::uint32_t w, std::uint32_t h) {
    if (!gamma_pipeline_) {
        PipelineDesc pd;
        pd.vertex = openbl_gamma_vs_code;
        pd.pixel = openbl_gamma_ps_code;
        pd.push_constant_size = 16;
        pd.cull = CullMode::None;
        pd.depth_test = false;
        pd.depth_write = false;
        pd.texture_count = 1;
        gamma_pipeline_ = create_pipeline(pd);
    }
    if (!gamma_sampler_) {
        SamplerDesc sd;
        sd.filter = Filter::Nearest;
        sd.address = AddressMode::Clamp;
        sd.max_anisotropy = 1.0f;
        gamma_sampler_ = create_sampler(sd);
    }
    if (!gamma_fbo_) {
        GLint prev_fbo = 0, prev_tex = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);
        glGenTextures(1, &gamma_color_tex_);
        glBindTexture(GL_TEXTURE_2D, gamma_color_tex_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(w), static_cast<GLsizei>(h), 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        glGenFramebuffers(1, &gamma_fbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, gamma_fbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gamma_color_tex_, 0);
        const GLenum draw_buffer = GL_COLOR_ATTACHMENT0;
        glDrawBuffers(1, &draw_buffer);
        check_fbo("gamma FBO");
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev_tex));
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev_fbo));
    }
}

void GlesDevice::ensure_present_resources() {
    if (!present_pipeline_) {
        PipelineDesc pd;
        pd.vertex = openbl_present_vs_code;
        pd.pixel = openbl_present_ps_code;
        pd.push_constant_size = 0;
        pd.cull = CullMode::None;
        pd.depth_test = false;
        pd.depth_write = false;
        pd.texture_count = 1;
        present_pipeline_ = create_pipeline(pd);
    }
    if (!present_sampler_) {
        SamplerDesc sd;
        // Linear: the frame may be smaller than the surface (the Resolution
        // choice), and the stretch smooths it. At 1:1 a fullscreen triangle's
        // texel centres land on the pixel centres, where linear is nearest.
        sd.filter = Filter::Linear;
        sd.address = AddressMode::Clamp;
        sd.max_anisotropy = 1.0f;
        present_sampler_ = create_sampler(sd);
    }
}

CommandList* GlesDevice::begin_frame(const FrameDesc& desc) {
    context_.make_current();
    auto size = context_.size();
    // SDL's pixel size on Android is the device's (the panel including the
    // cutout); the drawable is the EGL surface's, which is smaller. Draw at
    // the surface's size: that is what the driver composites.
    if (const auto egl = egl_surface_size(); egl.first && egl.second && egl != size) {
        // The surface's size can change under SDL (the phone's sixth run:
        // 2264x1026 on the first frame, 2400x1080 after the first swap), so
        // each change is logged, not just the first.
        static std::pair<std::uint32_t, std::uint32_t> last_egl{0, 0};
        static int changes_logged = 0;
        if (egl != last_egl && changes_logged++ < 6) {
            std::cout << "gles: drawing at the egl surface's " << egl.first << "x" << egl.second
                      << " (SDL said " << size.first << "x" << size.second << ")\n";
            std::cout.flush();
        }
        last_egl = egl;
        size = egl;
    }
    surface_w_ = size.first;
    surface_h_ = size.second;
    if (frame_w_ && frame_h_ && size.first && size.second) {
        // The Resolution choice: the frame is drawn at its width, at the
        // surface's aspect (the phone's panel is far from the desktop list's
        // 4:3 and 16:9), and stretched over the surface at the present.
        const std::uint32_t w = std::min(frame_w_, size.first);
        size = {w, std::max(1u, static_cast<std::uint32_t>(
                                     std::lround(static_cast<double>(w) * size.second / size.first)))};
    }
    if (width_ != size.first || height_ != size.second) {
        std::cout << "gles: frame size " << size.first << "x" << size.second
                  << "; surface " << surface_w_ << "x" << surface_h_
                  << "; requested " << frame_w_ << "x" << frame_h_ << "\n";
    }
    width_ = size.first;
    height_ = size.second;
    if (width_ == 0 || height_ == 0) {
        return nullptr;
    }
    ensure_window_resources(width_, height_, wanted_samples_);
    gamma_frame_ = std::abs(output_gamma_ - 1.0f) > 1e-4f;
    if (gamma_frame_) {
        ensure_gamma_resources(width_, height_);
    }
    const GLuint draw_fbo = window_samples_ > 1 ? window_msaa_fbo_ : window_resolve_fbo_;
    glBindFramebuffer(GL_FRAMEBUFFER, draw_fbo);
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    // A clear before the offscreen passes can make a tile GPU store the
    // empty window and reload it later. Clear at the first window command.
    list_.window_clear_ = desc;
    list_.clear_pending_ = true;
    if (!first_begin_logged_) {
        first_begin_logged_ = true;
        std::cout << "gles: first frame begun " << width_ << "x" << height_ << "\n";
        std::cout.flush();
    }
    if (frames_ < 5) {
        std::cout << "gles: frame " << (frames_ + 1) << " begun " << width_ << "x" << height_ << "\n";
        std::cout.flush();
    }
    list_.reset_frame();
    gpu_timer_.sample(frames_ + 1);
    gpu_pass_timer_.sample(gpu_timer_, frames_ + 1);
    list_.set_window_target(draw_fbo, width_, height_, window_samples_);
    list_.bind_shader_data_texture();
    list_.in_frame_ = true;
    return &list_;
}

void GlesDevice::resolve_window() {
    if (window_samples_ <= 1) {
        return;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, window_msaa_fbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, window_resolve_fbo_);
    glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(0, 0, static_cast<GLint>(width_), static_cast<GLint>(height_), 0, 0,
                      static_cast<GLint>(width_), static_cast<GLint>(height_), GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, window_resolve_fbo_);
}

void GlesDevice::draw_gamma_pass() {
    ensure_gamma_resources(width_, height_);
    glBindFramebuffer(GL_FRAMEBUFFER, gamma_fbo_);
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    list_.draw_gamma(static_cast<const GlesPipeline&>(*gamma_pipeline_), window_color_tex_,
                     static_cast<const GlesSampler&>(*gamma_sampler_),
                     output_gamma_, width_, height_);
}

void GlesDevice::present(GLuint texture, std::uint32_t w, std::uint32_t h) {
    // The frame may be drawn at the Resolution choice's size (smaller than
    // the surface): it stretches over the whole surface either way.
    (void)w;
    (void)h;
    ensure_present_resources();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, static_cast<GLsizei>(surface_w_ ? surface_w_ : width_),
               static_cast<GLsizei>(surface_h_ ? surface_h_ : height_));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_RASTERIZER_DISCARD);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    // The offscreen frame has Vulkan's orientation (row 0 = the scene's top);
    // the panel's default framebuffer has GL's (row 0 = bottom). The shader
    // flips the texture coordinate vertically while drawing a full-screen
    // triangle, instead of blitting between framebuffers.
    list_.draw_present(static_cast<const GlesPipeline&>(*present_pipeline_), texture,
                       static_cast<const GlesSampler&>(*present_sampler_));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GlesDevice::log_first_frame_readback(const char* label, GLuint fbo, std::uint32_t w, std::uint32_t h) {
    if (w == 0 || h == 0) {
        return;
    }
    GLint prev_read_fbo = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev_read_fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    if (fbo == 0) {
        // Do not glReadPixels the window surface: on the phone's Mali driver a
        // default-framebuffer readback returned all zeros and can disturb the
        // driver's window surface. The offscreen target is the useful check.
        std::cout << "gles: first frame default readback skipped (window surface)\n";
        std::cout.flush();
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prev_read_fbo));
        return;
    }
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(w) * h * 4);
    glReadPixels(0, 0, static_cast<GLsizei>(w), static_cast<GLsizei>(h), GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    const bool ok = check_gl("first frame readback");
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prev_read_fbo));
    if (!ok) {
        std::cout << "gles: first frame " << label << " readback failed\n";
        std::cout.flush();
        return;
    }
    const std::size_t pixel_count = static_cast<std::size_t>(w) * h;
    std::uint64_t sums[4] = {0, 0, 0, 0};
    std::size_t nonblack = 0;
    for (std::size_t i = 0; i < pixel_count; ++i) {
        const std::uint8_t* p = pixels.data() + i * 4;
        if (p[0] || p[1] || p[2]) {
            ++nonblack;
        }
        for (int c = 0; c < 4; ++c) {
            sums[c] += p[c];
        }
    }
    const std::size_t center = (static_cast<std::size_t>(h) / 2) * w + w / 2;
    const std::uint8_t* cp = pixels.data() + center * 4;
    std::cout << "gles: first frame " << label << " readback " << w << "x" << h << ": nonblack=" << nonblack
              << "/" << pixel_count << " avg=(" << (sums[0] / pixel_count) << "," << (sums[1] / pixel_count) << ","
              << (sums[2] / pixel_count) << "," << (sums[3] / pixel_count) << ") center=("
              << static_cast<int>(cp[0]) << "," << static_cast<int>(cp[1]) << "," << static_cast<int>(cp[2]) << ","
              << static_cast<int>(cp[3]) << ")\n";
    std::cout.flush();
}

// The EGL draw surface's own size, from EGL itself. SDL's pixel size on
// Android is the device's (the panel including the cutout), which the phone's
// window surface is not: the context was told 2400x1080 while the surface the
// driver composites is 2264x1026. SDL owns the display, so the functions come
// from libEGL by name.
std::pair<std::uint32_t, std::uint32_t> GlesDevice::egl_surface_size() const {
    std::pair<std::uint32_t, std::uint32_t> size{0, 0};
#if defined(__ANDROID__)
    // SDL may load libEGL privately, so the symbols are not always in the
    // global scope (the phone's fifth run: every dlsym came back null).
    // dlopen the library ourselves and take them from there.
    static const auto resolved = [] {
        struct Fn {
            void* (*get_display)() = nullptr;
            void* (*get_surface)(int) = nullptr;
            unsigned (*query)(void*, void*, int, int*) = nullptr;
            const char* failed = nullptr;
        } fn;
        void* handle = dlsym(RTLD_DEFAULT, "eglGetCurrentDisplay");
        if (!handle) {
            handle = dlopen("libEGL.so", RTLD_NOW | RTLD_GLOBAL);
            if (!handle) {
                fn.failed = "dlopen libEGL.so";
                return fn;
            }
        }
        fn.get_display = reinterpret_cast<void* (*)()>(dlsym(handle, "eglGetCurrentDisplay"));
        fn.get_surface = reinterpret_cast<void* (*)(int)>(dlsym(handle, "eglGetCurrentSurface"));
        fn.query = reinterpret_cast<unsigned (*)(void*, void*, int, int*)>(dlsym(handle, "eglQuerySurface"));
        if (!fn.get_display) {
            fn.failed = "eglGetCurrentDisplay";
        } else if (!fn.get_surface) {
            fn.failed = "eglGetCurrentSurface";
        } else if (!fn.query) {
            fn.failed = "eglQuerySurface";
        }
        return fn;
    }();
    static bool failure_logged = false;
    if (resolved.failed) {
        if (!failure_logged) {
            failure_logged = true;
            std::cout << "gles: egl surface size unavailable (" << resolved.failed << ")\n";
            std::cout.flush();
        }
        return size;
    }
    void* display = resolved.get_display();
    void* surface = resolved.get_surface(0x3059 /* EGL_DRAW */);
    int w = 0, h = 0;
    if (display && surface && resolved.query(display, surface, 0x3057 /* EGL_WIDTH */, &w) &&
        resolved.query(display, surface, 0x3056 /* EGL_HEIGHT */, &h) && w > 0 && h > 0) {
        size = {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h)};
    } else if (!failure_logged) {
        failure_logged = true;
        std::cout << "gles: egl surface size unavailable (display " << display << ", surface " << surface << ")\n";
        std::cout.flush();
    }
#endif
    return size;
}

void GlesDevice::log_window_surface() {
    const auto egl = egl_surface_size();
    if (egl.first && egl.second) {
        std::cout << "gles: first frame egl surface " << egl.first << "x" << egl.second << " (drawn " << width_ << "x"
                  << height_ << ")\n";
    } else {
        std::cout << "gles: first frame egl surface query failed\n";
    }
    // What the panel's default framebuffer took, read back before the swap
    // (after it the back buffer's contents are undefined). Small probes only:
    // a full-surface readback returned zeros and disturbed this driver
    // (607889b3), and the shader-present path has never been read back on it
    // at all. Non-zero here with a black screen means the draw landed and the
    // problem is the surface's compositing; zeros mean it never reached FB0.
    const std::pair<std::uint32_t, std::uint32_t> points[] = {
        {width_ / 8, height_ / 8},   {width_ / 4, height_ / 4},   {width_ / 2, height_ / 2},
        {3 * width_ / 4, 3 * height_ / 4}, {width_ - 1, height_ - 1}};
    std::cout << "gles: first frame window-surface probes:";
    for (const auto& [x, y] : points) {
        std::uint8_t p[4] = {};
        glReadPixels(static_cast<GLint>(x), static_cast<GLint>(y), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        std::cout << " (" << x << "," << y << ")=(" << static_cast<int>(p[0]) << "," << static_cast<int>(p[1]) << ","
                  << static_cast<int>(p[2]) << "," << static_cast<int>(p[3]) << ")";
    }
    const bool ok = check_gl("window surface probes");
    std::cout << (ok ? "" : " GL errors") << "\n";
    std::cout.flush();
}

void GlesDevice::read_capture(GLuint fbo, std::uint32_t w, std::uint32_t h) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    const std::size_t bytes = static_cast<std::size_t>(w) * h * 4;
    readback_.resize(bytes);
    glReadPixels(0, 0, static_cast<GLsizei>(w), static_cast<GLsizei>(h), GL_RGBA, GL_UNSIGNED_BYTE,
                 readback_.data());
    if (!check_gl("glReadPixels")) {
        return;
    }
    CapturedImage image;
    image.width = w;
    image.height = h;
    // The offscreen frame's row 0 is the scene's top, which is what
    // CapturedImage wants, so no row flip here.
    image.rgba = readback_;
    captured_ = std::move(image);
}

void GlesDevice::end_frame() {
    if (!list_.in_frame_) {
        return;
    }
    if (list_.target_active_) {
        list_.end_render_target();
    }
    list_.clear_window_if_needed(); // Also present a correctly cleared empty frame.
    constexpr GLenum depth = GL_DEPTH_ATTACHMENT;
    glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &depth);
    resolve_window();
    GLuint final_fbo = window_resolve_fbo_;
    GLuint final_texture = window_color_tex_;
    if (gamma_frame_) {
        draw_gamma_pass();
        final_fbo = gamma_fbo_;
        final_texture = gamma_color_tex_;
    }
    if (capture_requested_) {
        capture_requested_ = false;
        read_capture(final_fbo, width_, height_);
    }
    if (frames_ < 5) {
        std::cout << "gles: frame " << (frames_ + 1) << " drawn; presenting\n";
        std::cout.flush();
    }
    if (frames_ < 3) {
        // A surface test, not a frame: the first 3 frames are a solid red
        // clear of the window surface, with no texture draw at all. The
        // phone's fifth run answered the question it was built for (the
        // probes read red and the screen was red: the surface composites),
        // so only a short marker is left: a red flash, then whatever the
        // present draw does — the menu if it works, black if it does not.
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(1.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        if (frames_ == 0) {
            std::cout << "gles: frames 0-2 are a red surface test (no texture draw)\n";
            std::cout.flush();
        }
    } else {
        // The color texture of the final pass, not its FBO: a framebuffer
        // object is not a texture name, and binding one was silently refused
        // (the phone's sixth run: the present sampled whatever unit 1 still
        // held and the screen was white while the readback proved the
        // offscreen frame had the menu in it).
        present(final_texture, width_, height_);
    }
    gpu_pass_timer_.mark("frame tail and present");
    gpu_pass_timer_.active = false;
    if (gpu_timer_.active) {
        gpu_timer_.end(GpuTimer::elapsed);
        gpu_timer_.active = false;
    }
    if (frames_ == 0) {
        log_window_surface();
    }
    if (frames_ < 5) {
        std::cout << "gles: frame " << (frames_ + 1) << " presented; swapping\n";
        std::cout.flush();
    }
    if (frames_ == 0) {
        log_first_frame_readback("final", final_fbo, width_, height_);
    }
    list_.end_shader_writes();
    list_.in_frame_ = false;
    const auto before = std::chrono::steady_clock::now();
    const bool swapped = context_.swap_buffers();
    if (!swapped) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            std::cout << "gles: SDL_GL_SwapWindow failed; the surface is gone (a pause or a rotation)\n";
        }
    }
    const auto after = std::chrono::steady_clock::now();
    ++frames_;
    if (frames_ == 1) {
        std::cout << "gles: first frame ended; swap=" << (swapped ? "ok" : "failed") << " size=" << width_ << "x"
                  << height_ << "\n";
        std::cout.flush();
    } else if (frames_ < 5) {
        std::cout << "gles: frame " << frames_ << " ended; swap=" << (swapped ? "ok" : "failed") << "\n";
        std::cout.flush();
    }
    frame_ms_ = std::chrono::duration<double, std::milli>(after - before).count();
    total_ms_ += frame_ms_;
    if (frames_ <= 20) {
        // Where the ~2 s a frame goes: in the swap (a surface the compositor
        // is not consuming stalls eglSwapBuffers) or in the frame's own work.
        std::cout << "gles: frame " << frames_ << " swap took " << frame_ms_ << " ms\n";
        std::cout.flush();
    }
    if (frames_ % 60 == 0) {
        std::cout << "gles: presented " << frames_ << " frames, last " << frame_ms_ << " ms, mean "
                  << total_ms_ / static_cast<double>(frames_) << " ms\n";
        std::cout << "gles: texture lifetime allocations=" << texture_creations_ << " updates=" << texture_updates_
                  << " update_bytes=" << texture_update_bytes_ << " cumulative_estimated_bytes="
                  << texture_estimated_bytes_ << "\n";
        std::cout.flush();
    }
    const bool clean = check_gl("end_frame");
    if (list_.check_load_passes_) {
        std::cout << "gles: scene after uploads frame=" << frames_ << " triangles=" << list_.triangles_
                  << " swap=" << (swapped ? "ok" : "failed") << " end_gl=" << (clean ? "ok" : "error")
                  << '\n' << std::flush;
    }
    list_.report_frame();
}

void GlesCommandList::reset_frame() {
    ++diagnostic_frame_;
    check_load_passes_ = false;
    shadow_triangles_ = shadow_start_ = 0;
    // A prime interval visits both banks and avoids sampling only GPU timer frames.
    measure_calls_ = slow_reports_ < 12 || diagnostic_frame_ % 61 == 0;
    call_stats_ = {};
    upload_calls_ = data_bytes_ = data_upload_rows_ = triangles_ = push_wraps_ = 0;
    skipped_pipeline_ = skipped_textures_ = skipped_vertex_ = skipped_index_ = skipped_shader_bind_ = skipped_vao_ = 0;
    largest_target_w_ = largest_target_h_ = 0;
    frame_start_ = std::chrono::steady_clock::now();
    pipeline_ = nullptr;
    bind_group_ = nullptr;
    vertex_buffer_ = nullptr;
    vertex_offset_ = 0;
    index_buffer_ = nullptr;
    index_offset_ = 0;
    target_ = nullptr;
    target_active_ = false;
    window_used_ = false;
    shader_data_blocks_.clear();
    pipeline_state_dirty_ = true;
    bound_vao_ = 0;
    bound_index_buffer_ = 0;
    shader_data_slot_ = -1;
    cached_blocks_.clear();
    view_count_ = 0;
    page_ = page_cursor_ = 0;
    bound_range_ = ~std::uint64_t{0};
    cached_bytes_.clear();
    reused_bytes_ = reused_blocks_ = 0;
    push_cursor_ = 0;
    fresh_push_store_ = true;
}

void GlesCommandList::gpu_checkpoint(const char* label) {
    if (std::strcmp(label, "before scene recording") == 0) {
        // Loading-screen frames can interleave with a map's texture uploads.
        check_load_passes_ = device_.texture_creations_ - last_texture_count_ >= 16;
        last_texture_count_ = device_.texture_creations_;
    }
    if (check_load_passes_ && !check_gl(label)) fail("GL error during first scene passes");
    if (std::strcmp(label, "before character shadow receivers") == 0) shadow_start_ = triangles_;
    if (std::strcmp(label, "character shadow receivers") == 0) shadow_triangles_ += triangles_ - shadow_start_;
    device_.gpu_pass_timer_.mark(label);
}

void GlesCommandList::report_frame() {
    const double elapsed = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - frame_start_).count();
    // Keep periodic samples even when the frame is fast, to avoid selection bias.
    if (!measure_calls_ || ((elapsed < 48.0 || slow_reports_ >= 12) && diagnostic_frame_ % 61 != 0)) return;
    if (elapsed >= 48.0) ++slow_reports_;
    std::cout << "gles: sampled frame " << diagnostic_frame_ << " " << window_width_ << "x" << window_height_
              << " samples=" << window_samples_ << " elapsed_ms=" << elapsed
              << " largest_target=" << largest_target_w_ << "x" << largest_target_h_ << "\n";
    static constexpr const char* names[] = {"pipeline", "textures", "vertex", "push", "push_upload", "push_range", "shader_upload", "shader_bind", "draw", "shader_map", "shader_subdata", "shader_view"};
    static_assert(std::size(names) == CallCount);
    std::cout << "gles: CPU call timings (ms/count):";
    for (std::size_t i = 0; i < call_stats_.size(); ++i) {
        std::cout << " " << names[i] << "=" << call_stats_[i].ms << "/" << call_stats_[i].calls;
    }
    std::cout << " shader_bytes=" << data_bytes_ << " upload_rows=" << data_upload_rows_ << " upload_calls=" << upload_calls_
              << " reused_blocks=" << reused_blocks_ << " reused_bytes=" << reused_bytes_
              << " uploaded_bytes=" << data_bytes_ - reused_bytes_
              << " storage_blocks=" << view_count_ << " storage_pages=" << (!view_count_ ? 0 : page_ + 1)
              << " state_skips=pipeline/" << skipped_pipeline_ << ",textures/" << skipped_textures_
              << ",vertex/" << skipped_vertex_ << ",index/" << skipped_index_ << ",shader/" << skipped_shader_bind_
              << ",vao/" << skipped_vao_
              << " push_path=" << (map_push_ ? "mapped" : "subdata") << " triangles=" << triangles_
              << " shadow_receiver_triangles=" << shadow_triangles_ << " push_wraps=" << push_wraps_ << "\n";
}

void GlesCommandList::set_window_target(GLuint fbo, std::uint32_t width, std::uint32_t height,
                                        std::uint32_t samples) {
    window_fbo_ = fbo;
    window_width_ = width;
    window_height_ = height;
    window_samples_ = samples;
    current_fbo_ = fbo;
    current_width_ = width;
    current_height_ = height;
    current_samples_ = samples;
    current_format_ = Format::RGBA8_UNorm;
}

void GlesCommandList::clear_window_if_needed() {
    if (target_active_ || !clear_pending_) return;
    const auto& c = window_clear_.clear_color;
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glClearColor(c[0], c[1], c[2], c[3]);
    glClearDepthf(0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    clear_pending_ = false;
}

void GlesCommandList::restore_window_target() {
    glBindFramebuffer(GL_FRAMEBUFFER, window_fbo_);
    current_fbo_ = window_fbo_;
    current_width_ = window_width_;
    current_height_ = window_height_;
    current_samples_ = window_samples_;
    current_format_ = Format::RGBA8_UNorm;
    pipeline_state_dirty_ = true;
    glViewport(0, 0, static_cast<GLsizei>(current_width_), static_cast<GLsizei>(current_height_));
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, static_cast<GLsizei>(current_width_), static_cast<GLsizei>(current_height_));
}

void GlesCommandList::bind_shader_data_texture() {
    if (device_.storage_align()) return;
    // The frame's default: slot 0. Each draw that places shader data binds
    // its own block's slot (bind_shader_data).
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, device_.shader_data_texture(0));
    shader_data_slot_ = 0;
    glBindSampler(0, device_.shader_data_sampler());
    glBindBufferRange(GL_UNIFORM_BUFFER, 1, device_.shader_data_ubo(), 0, 16);
}

void GlesCommandList::bind_texture_unit(std::uint32_t unit, const GlesTexture& texture, const GlesSampler* sampler) {
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    glBindTexture(texture.target(), texture.id());
    glBindSampler(unit, sampler ? sampler->id() : 0);
}

void GlesCommandList::apply_vertex_layout() {
    if (!pipeline_) {
        return;
    }
    if (bound_vao_ != pipeline_->vao()) {
        glBindVertexArray(pipeline_->vao());
        bound_vao_ = pipeline_->vao();
        bound_index_buffer_ = 0; // GL_ELEMENT_ARRAY_BUFFER is VAO state.
    }
    if (!vertex_buffer_) {
        return;
    }
    const PipelineDesc& d = pipeline_->desc();
    glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_->id());
    for (const VertexAttribute& attr : d.attributes) {
        const GlAttribute a = gl_attribute(attr.format);
        const auto offset = static_cast<std::uintptr_t>(vertex_offset_ + attr.offset);
        const void* ptr = reinterpret_cast<const void*>(offset);
        if (a.integer) {
            glVertexAttribIPointer(attr.location, a.size, a.type, static_cast<GLsizei>(d.vertex_stride), ptr);
        } else {
            glVertexAttribPointer(attr.location, a.size, a.type, a.normalized, static_cast<GLsizei>(d.vertex_stride),
                                  ptr);
        }
        glEnableVertexAttribArray(attr.location);
    }
}

void GlesCommandList::apply_pipeline_state() {
    if (!pipeline_) {
        return;
    }
    const PipelineDesc& d = pipeline_->desc();
    if (d.cull == CullMode::None) {
        glDisable(GL_CULL_FACE);
    } else {
        glEnable(GL_CULL_FACE);
        glCullFace(d.cull == CullMode::Back ? GL_BACK : GL_FRONT);
        // The projection is Y-flipped for Vulkan and the offscreen frame keeps
        // Vulkan's orientation, so a triangle's winding in GL is the opposite
        // of Vulkan's front-face setting.
        glFrontFace(d.front_counter_clockwise ? GL_CW : GL_CCW);
    }
    if (d.depth_test) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    glDepthFunc(GL_GEQUAL); // Reversed depth: the nearer wins.
    glDepthMask(d.depth_write ? GL_TRUE : GL_FALSE);
    switch (d.blend) {
    case BlendMode::Opaque:
        glDisable(GL_BLEND);
        break;
    case BlendMode::Alpha:
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
    case BlendMode::Additive:
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
    case BlendMode::Modulate:
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_DST_COLOR, GL_SRC_COLOR, GL_ZERO, GL_ONE);
        break;
    case BlendMode::Premultiplied:
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
    }
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const bool a2c = d.alpha_to_coverage && d.blend == BlendMode::Opaque && current_samples_ > 1;
    if (a2c) {
        glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    } else {
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
    const bool float_target = current_format_ == Format::RGBA16_Float;
    glUseProgram(pipeline_->program(a2c, float_target));
    apply_vertex_layout();
}

void GlesCommandList::set_pipeline(const Pipeline& pipeline) {
    const CallTimer timer(measured(PipelineCall));
    const auto* next = &static_cast<const GlesPipeline&>(pipeline);
    if (pipeline_ == next && !pipeline_state_dirty_) {
        ++skipped_pipeline_;
        return;
    }
    pipeline_ = next;
    if (!target_active_) {
        clear_window_if_needed();
        window_used_ = true;
    }
    apply_pipeline_state();
    pipeline_state_dirty_ = false;
}

void GlesCommandList::set_bind_group(const BindGroup& group) {
    const CallTimer timer(measured(TexturesCall));
    const auto* next = &static_cast<const GlesBindGroup&>(group);
    if (bind_group_ == next) {
        ++skipped_textures_;
        return;
    }
    bind_group_ = next;
    const auto& textures = bind_group_->textures();
    for (std::size_t i = 0; i < textures.size(); ++i) {
        bind_texture_unit(static_cast<std::uint32_t>(i + 1), *textures[i], bind_group_->sampler());
    }
}

void GlesCommandList::set_vertex_buffer(const Buffer& buffer, std::size_t offset) {
    const CallTimer timer(measured(VertexCall));
    const auto* next = &static_cast<const GlesBuffer&>(buffer);
    if (vertex_buffer_ == next && vertex_offset_ == offset) {
        ++skipped_vertex_;
        return;
    }
    vertex_buffer_ = next;
    vertex_offset_ = offset;
    if (pipeline_) {
        apply_vertex_layout();
    }
}

void GlesCommandList::set_index_buffer(const Buffer& buffer, std::size_t offset) {
    const auto* next = &static_cast<const GlesBuffer&>(buffer);
    if (index_buffer_ == next && index_offset_ == offset) {
        ++skipped_index_;
        return;
    }
    index_buffer_ = next;
    index_offset_ = offset;
}

void GlesCommandList::push_constants(const void* data, std::uint32_t size) {
    const CallTimer timer(measured(PushCall));
    if (!pipeline_) {
        fail("no pipeline bound");
    }
    if (size > pipeline_->push_size()) {
        fail("push constants larger than the pipeline declares");
    }
    if (size == 0) {
        return;
    }
    if (pipeline_->push_size() == 0) {
        fail("pipeline has no push constants");
    }
    const std::size_t block_size = std::max<std::size_t>(pipeline_->push_size(), size);
    push_scratch_.assign(block_size, 0);
    std::memcpy(push_scratch_.data(), data, size);
    if (pipeline_->row_major_push_matrix() && size >= sizeof(float) * 16) {
        std::array<float, 16> column_major{};
        std::array<float, 16> row_major{};
        std::memcpy(column_major.data(), push_scratch_.data(), sizeof(column_major));
        for (std::size_t row = 0; row < 4; ++row) {
            for (std::size_t column = 0; column < 4; ++column) {
                row_major[row * 4 + column] = column_major[column * 4 + row];
            }
        }
        std::memcpy(push_scratch_.data(), row_major.data(), sizeof(row_major));
    }
    upload_push(push_scratch_.data(), block_size);
}

// GLES has no push constants. Stream each block into its own aligned range.
// Orphan the store on first use each frame and on wrap: earlier draws retain
// the old storage. Within a store the cursor only advances, so an unsynchronized
// write never overlaps a submitted range. Unmap before issuing any draw.
void GlesCommandList::upload_push(const void* bytes, std::size_t size) {
    const std::size_t capacity = device_.push_capacity();
    if (!size || size > capacity) {
        fail("push constants exceed uniform stream capacity");
    }
    if (push_cursor_ > capacity - size) {
        ++push_wraps_;
        push_cursor_ = 0;
        fresh_push_store_ = true;
    }
    const auto offset = static_cast<GLintptr>(push_cursor_);
    const auto length = static_cast<GLsizeiptr>(size);
    const std::size_t alignment = device_.uniform_align();
    push_cursor_ = (push_cursor_ + size + alignment - 1) / alignment * alignment;
    {
        const CallTimer upload(measured(UploadCall));
        glBindBuffer(GL_UNIFORM_BUFFER, device_.push_ubo());
        if (fresh_push_store_) {
            glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(capacity), nullptr, GL_STREAM_DRAW);
            if (glGetError() != GL_NO_ERROR) {
                // Never issue unsynchronized writes if orphaning was unsuccessful.
                map_push_ = false;
                std::cerr << "gles: push store allocation error; using synchronized updates\n";
            }
            fresh_push_store_ = false;
        }
        if (map_push_) {
            void* mapped = glMapBufferRange(GL_UNIFORM_BUFFER, offset, length,
                                            GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);
            if (mapped) {
                std::memcpy(mapped, bytes, size);
                if (glUnmapBuffer(GL_UNIFORM_BUFFER) != GL_TRUE) {
                    // Unmap failure invalidates the store. Replace it before
                    // falling back and rewrite the entire current block.
                    glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(capacity), nullptr, GL_STREAM_DRAW);
                    map_push_ = false;
                }
            } else {
                map_push_ = false;
            }
            if (!map_push_) {
                std::cerr << "gles: push mapping failed; using synchronized updates, error=" << glGetError() << "\n";
            }
        }
        if (!map_push_) {
            glBufferSubData(GL_UNIFORM_BUFFER, offset, length, bytes);
        }
    }
    const CallTimer binding(measured(RangeCall));
    glBindBufferRange(GL_UNIFORM_BUFFER, 0, device_.push_ubo(), offset, length);
}

void GlesCommandList::begin_shader_writes() {
    auto& fence = shader_fences_[shader_bank()];
    shader_map_safe_ = shader_fences_ok_;
    if (!fence) return;
    const GLenum status = glClientWaitSync(fence, 0, 0);
    glDeleteSync(fence);
    fence = nullptr;
    shader_map_safe_ = status == GL_ALREADY_SIGNALED || status == GL_CONDITION_SATISFIED;
    if (status == GL_WAIT_FAILED) check_gl("shader bank fence poll");
}

void GlesCommandList::end_shader_writes() {
    if (!view_count_ || !shader_fences_ok_) return;
    auto& fence = shader_fences_[shader_bank()];
    fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!fence) {
        shader_fences_ok_ = false;
        check_gl("shader bank fence creation");
    }
}

void GlesCommandList::add_shader_page(std::vector<GLuint>& bank) {
    if (!check_gl("before shader buffer creation")) fail("GL error before shader buffer creation");
    GLuint id = 0;
    glGenBuffers(1, &id);
    glBindBuffer(GL_TEXTURE_BUFFER, id);
    glBufferData(GL_TEXTURE_BUFFER, page_capacity, nullptr, GL_DYNAMIC_DRAW);
    if (!check_gl("new shader buffer")) {
        glDeleteBuffers(1, &id);
        fail("could not reserve shader buffer");
    }
    bank.push_back(id);
}

// Each range stays immutable through the end of the frame. Keep overflow
// pages for later frames, too: never orphan a buffer with live texture views.
ShaderDataRef GlesCommandList::stream_data(const void* data, std::size_t size) {
    if (!view_count_) begin_shader_writes();
    auto& bank = pages_[shader_bank()];
    const auto alignment = device_.storage_align();
    if (size % 16) {
        data_scratch_.assign((size + 15) / 16 * 16, 0);
        std::memcpy(data_scratch_.data(), data, size);
        data = data_scratch_.data();
        size = data_scratch_.size();
    }
    if (page_cursor_ + size > page_capacity) {
        ++page_;
        page_cursor_ = 0;
    }
    if (page_ == bank.size()) add_shader_page(bank);
    const Range r{bank[page_], static_cast<GLintptr>(page_cursor_), static_cast<GLsizeiptr>(size)};
    if (!page_cursor_ && !check_gl("before shader upload")) fail("GL error before shader upload");
    glBindBuffer(GL_TEXTURE_BUFFER, r.buffer);
    // The cursor advances monotonically. Earlier draws in this frame can
    // only read disjoint ranges; a pending older frame requires GL ordering.
    if (shader_map_safe_) {
        const CallTimer map(measured(ShaderMap));
        void* dst = glMapBufferRange(GL_TEXTURE_BUFFER, r.offset, r.size,
                                     GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);
        if (dst) {
            std::memcpy(dst, data, size);
            if (!glUnmapBuffer(GL_TEXTURE_BUFFER)) fail("shader buffer invalidated");
        } else {
            check_gl("shader range map");
            shader_map_safe_ = false;
        }
    }
    if (!shader_map_safe_) {
        const CallTimer subdata(measured(ShaderSubdata));
        glBufferSubData(GL_TEXTURE_BUFFER, r.offset, r.size, data);
    }
    if (!page_cursor_ && !check_gl("first shader range upload")) fail("shader range upload failed");
    page_cursor_ = (page_cursor_ + size + alignment - 1) / alignment * alignment;
    const CallTimer view(measured(ShaderView));
    if (view_count_ == views_.size()) {
        GLuint id = 0;
        glGenTextures(1, &id);
        views_.push_back(id);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_BUFFER, views_[view_count_]);
    device_.texture_range(GL_TEXTURE_BUFFER, GL_RGBA32UI, r.buffer, r.offset, r.size);
    bound_range_ = view_count_++;
    return {bound_range_};
}

ShaderDataRef GlesCommandList::set_shader_data(const void* data, std::size_t size) {
    const CallTimer timer(measured(DataCall));
    data_bytes_ += size;
    if (!pipeline_) {
        fail("no pipeline bound");
    }
    if (!pipeline_->desc().shader_data) {
        fail("bound pipeline does not use shader data");
    }
    if (size == 0 || size > kMaxShaderDataSize) {
        fail("bad shader data size");
    }
    // Opaque and translucent passes may submit identical material tables.
    // Compare every byte, including camera and light values. Buffer views
    // live for the frame; legacy texture slots expire on ring wrap.
    constexpr std::size_t cache_limit = 2 * 1024 * 1024;
    const bool streamed = device_.storage_align() != 0;
    const bool cacheable = size >= (streamed ? 16384u : 1024u);
    if (cacheable) {
        for (auto it = cached_blocks_.rbegin(); it != cached_blocks_.rend(); ++it) {
            if (!streamed && shader_data_block_ - it->block > static_cast<std::size_t>(device_.shader_data_slots())) break;
            if (it->size != size || std::memcmp(cached_bytes_.data() + it->offset, data, size) != 0) continue;
            bind_shader_data({it->block});
            ++reused_blocks_;
            reused_bytes_ += size;
            return {it->block};
        }
    }
    const auto remember = [&](std::size_t block) {
        if (!cacheable || cached_blocks_.size() >= 96 || size > cache_limit - cached_bytes_.size()) return;
        const auto offset = cached_bytes_.size();
        cached_blocks_.push_back({block, offset, size});
        const auto* src = static_cast<const std::uint8_t*>(data);
        cached_bytes_.insert(cached_bytes_.end(), src, src + size);
    };
    if (streamed) {
        const ShaderDataRef ref = stream_data(data, size);
        remember(ref.offset);
        return ref;
    }
    // One ring slot per block, at texel 0 (the device's member note tells
    // why): the upload lands in a texture whose previous reader was
    // kShaderDataSlots draws ago, so recording runs ahead of the GPU instead
    // of every draw waiting for the ones still reading the old block. The
    // block start is texel 0, which the constant UBO already says, so there
    // is no per-draw uniform upload at all.
    const std::size_t block = shader_data_block_++;
    const int slot = static_cast<int>(block % device_.shader_data_slots());
    const std::size_t padded = (size + 15) / 16 * 16;
    // Unit zero is reserved for shader data. Upload directly to the draw's
    // binding; avoid querying and restoring the last material texture.
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, device_.shader_data_texture(slot));
    shader_data_slot_ = slot; // A fresh upload also changes the live binding on unit zero.
    const auto* base = static_cast<const std::uint8_t*>(data);
    if (size != padded) {
        data_scratch_.resize(padded);
        std::memcpy(data_scratch_.data(), data, size);
        std::memset(data_scratch_.data() + size, 0, padded - size);
        base = data_scratch_.data();
    }
    constexpr std::size_t row = 1024 * 16;
    const auto full = static_cast<GLsizei>(padded / row);
    const auto tail = static_cast<GLsizei>((padded % row) / 16);
    if (full) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1024, full, GL_RGBA_INTEGER, GL_UNSIGNED_INT, base);
        ++upload_calls_;
    }
    if (tail) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, full, tail, 1, GL_RGBA_INTEGER, GL_UNSIGNED_INT,
                        base + (padded / row) * row);
        ++upload_calls_;
    }
    data_upload_rows_ += (padded + row - 1) / row;
    shader_data_blocks_.emplace(block, slot);
    remember(block);
    return {block};
}

void GlesCommandList::bind_shader_data(ShaderDataRef ref) {
    const CallTimer timer(measured(BindDataCall));
    if (!pipeline_) {
        fail("no pipeline bound");
    }
    if (!pipeline_->desc().shader_data) {
        fail("bound pipeline does not use shader data");
    }
    if (device_.storage_align()) {
        if (ref.offset >= view_count_) fail("invalid shader storage range");
        if (bound_range_ == ref.offset) {
            ++skipped_shader_bind_;
            return;
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_BUFFER, views_[ref.offset]);
        bound_range_ = ref.offset;
        return;
    }
    const auto it = shader_data_blocks_.find(ref.offset);
    if (it == shader_data_blocks_.end()) {
        fail("shader data not placed in this frame");
    }
    // A reused reference may survive a ring wrap. Restore its snapshot
    // before drawing if another upload has overwritten the original slot.
    if (shader_data_block_ - ref.offset > static_cast<std::size_t>(device_.shader_data_slots())) {
        for (const auto& entry : cached_blocks_) {
            if (entry.block != ref.offset) continue;
            const auto bytes = entry.size;
            const auto* src = cached_bytes_.data() + entry.offset;
            // Copy out before set_shader_data can grow the snapshot storage.
            const std::vector<std::uint8_t> copy(src, src + bytes);
            set_shader_data(copy.data(), bytes);
            return;
        }
    }
    // The block start is texel 0 (the constant UBO), so only the slot's
    // texture changes per draw.
    if (shader_data_slot_ == it->second) {
        ++skipped_shader_bind_;
        return;
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, device_.shader_data_texture(it->second));
    shader_data_slot_ = it->second;
}

void GlesCommandList::set_scissor(std::int32_t x, std::int32_t y, std::uint32_t width, std::uint32_t height) {
    clear_window_if_needed();
    // The offscreen target's row 0 is the scene's top (Vulkan's orientation),
    // so a top-left rectangle maps straight onto glScissor.
    (void)current_height_;
    const GLint sx = std::max<std::int32_t>(x, 0);
    const GLint sy = std::max<std::int32_t>(y, 0);
    glEnable(GL_SCISSOR_TEST);
    glScissor(sx, sy, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
}

void GlesCommandList::draw_indexed(std::uint32_t index_count, std::uint32_t first_index, std::int32_t vertex_offset) {
    const CallTimer timer(measured(DrawCall));
    triangles_ += index_count / 3;
    if (!pipeline_) {
        fail("no pipeline bound");
    }
    if (!index_buffer_) {
        fail("no index buffer bound");
    }
    if (vertex_offset != 0) {
        fail("draw_indexed vertex_offset is not supported on GLES 3.0");
    }
    if (bound_vao_ != pipeline_->vao()) {
        glBindVertexArray(pipeline_->vao());
        bound_vao_ = pipeline_->vao();
        bound_index_buffer_ = 0; // GL_ELEMENT_ARRAY_BUFFER is VAO state.
    } else {
        ++skipped_vao_;
    }
    if (bound_index_buffer_ != index_buffer_->id()) {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_buffer_->id());
        bound_index_buffer_ = index_buffer_->id();
    }
    const std::size_t offset = index_offset_ + static_cast<std::size_t>(first_index) * 4;
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(index_count), GL_UNSIGNED_INT,
                   reinterpret_cast<const void*>(offset));
}

void GlesCommandList::begin_render_target(const RenderTarget& target, const float clear_color[4]) {
    if (window_used_) {
        fail("render targets must be drawn before the window in a frame");
    }
    if (target_active_) {
        fail("render target already active");
    }
    const auto& t = static_cast<const GlesRenderTarget&>(target);
    if (static_cast<std::uint64_t>(t.width()) * t.height() >
        static_cast<std::uint64_t>(largest_target_w_) * largest_target_h_) {
        largest_target_w_ = t.width();
        largest_target_h_ = t.height();
    }
    target_ = &t;
    target_active_ = true;
    current_fbo_ = t.draw_fbo();
    current_width_ = t.width();
    current_height_ = t.height();
    current_samples_ = t.samples();
    current_format_ = t.format();
    pipeline_state_dirty_ = true;
    glBindFramebuffer(GL_FRAMEBUFFER, current_fbo_);
    t.ensure_lamp_storage();
    glViewport(0, 0, static_cast<GLsizei>(current_width_), static_cast<GLsizei>(current_height_));
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, static_cast<GLsizei>(current_width_), static_cast<GLsizei>(current_height_));
    if (clear_color) {
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glClearColor(clear_color[0], clear_color[1], clear_color[2], clear_color[3]);
        glClearDepthf(0.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
}

void GlesCommandList::end_color_target() {
    if (target_active_ && !target_->sampled_depth()) {
        constexpr GLenum depth = GL_DEPTH_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &depth);
    }
    end_render_target();
}

void GlesCommandList::end_render_target() {
    if (!target_active_ || !target_) {
        fail("no render target active");
    }
    const GlesRenderTarget& t = *target_;
    if (t.samples() > 1) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, t.msaa_fbo());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, t.resolve_fbo());
        glDisable(GL_SCISSOR_TEST);
        GLbitfield mask = GL_COLOR_BUFFER_BIT;
        if (t.sampled_depth()) {
            mask |= GL_DEPTH_BUFFER_BIT;
        }
        glBlitFramebuffer(0, 0, static_cast<GLint>(t.width()), static_cast<GLint>(t.height()), 0, 0,
                          static_cast<GLint>(t.width()), static_cast<GLint>(t.height()), mask, GL_NEAREST);
    }
    target_ = nullptr;
    target_active_ = false;
    restore_window_target();
}

void GlesCommandList::resume_render_target(const RenderTarget& target) {
    if (window_used_) {
        fail("render targets must be drawn before the window in a frame");
    }
    if (target_active_) {
        fail("render target already active");
    }
    const auto& t = static_cast<const GlesRenderTarget&>(target);
    target_ = &t;
    target_active_ = true;
    current_fbo_ = t.draw_fbo();
    current_width_ = t.width();
    current_height_ = t.height();
    current_samples_ = t.samples();
    current_format_ = t.format();
    pipeline_state_dirty_ = true;
    glBindFramebuffer(GL_FRAMEBUFFER, current_fbo_);
    glViewport(0, 0, static_cast<GLsizei>(current_width_), static_cast<GLsizei>(current_height_));
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, static_cast<GLsizei>(current_width_), static_cast<GLsizei>(current_height_));
}

void GlesCommandList::clear_depth() {
    clear_window_if_needed();
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean depth_mask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClearDepthf(0.0f);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDepthMask(depth_mask);
    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
}

void GlesCommandList::copy_to_cube_face(const RenderTarget& source, const Texture& cube, std::uint32_t face) {
    if (target_active_ || window_used_) {
        fail("cube faces are copied outside any pass, before the window");
    }
    const auto& src = static_cast<const GlesRenderTarget&>(source);
    const auto& dst = static_cast<const GlesTexture&>(cube);
    if (!dst.desc().cube || !dst.desc().updatable || face >= 6) {
        fail("copy_to_cube_face needs an updatable cube texture and a face under 6");
    }
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), dst.id(), 0);
    const GLenum draw_buffer = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &draw_buffer);
    check_fbo("cube face FBO");
    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.resolve_fbo());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glDisable(GL_SCISSOR_TEST);
    // Mirrored left to right, as the Vulkan backend blits it.
    glBlitFramebuffer(static_cast<GLint>(src.width()), 0, 0, static_cast<GLint>(src.height()), 0, 0,
                      static_cast<GLint>(dst.desc().width), static_cast<GLint>(dst.desc().height),
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    restore_window_target();
}

void GlesCommandList::generate_mips(const Texture& texture) {
    if (target_active_ || window_used_) {
        fail("mips are made outside any pass, before the window");
    }
    const auto& t = static_cast<const GlesTexture&>(texture);
    if (!t.desc().updatable) {
        fail("generate_mips needs an updatable texture");
    }
    TextureBindingGuard guard(t.target());
    glBindTexture(t.target(), t.id());
    glGenerateMipmap(t.target());
    check_gl("generate_mips");
}

void GlesCommandList::draw_gamma(const GlesPipeline& pipeline, GLuint frame_texture, const GlesSampler& sampler,
                                 float exponent, std::uint32_t width, std::uint32_t height) {
    (void)width;
    (void)height;
    glUseProgram(pipeline.program(false, false));
    glBindVertexArray(pipeline.vao());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, frame_texture);
    glBindSampler(1, sampler.id());
    const float data[4] = {exponent, 0.0f, 0.0f, 0.0f};
    upload_push(data, sizeof(data));
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void GlesCommandList::draw_present(const GlesPipeline& pipeline, GLuint frame_texture, const GlesSampler& sampler) {
    glUseProgram(pipeline.program(false, false));
    glBindVertexArray(pipeline.vao());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, frame_texture);
    glBindSampler(1, sampler.id());
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

#endif // OPENBL_HAVE_GLES

} // namespace

std::unique_ptr<Device> create_gles_device(platform::Window& window, const GlesOptions& options) {
#if defined(OPENBL_HAVE_GLES)
    return std::make_unique<GlesDevice>(window, options);
#else
    (void)window;
    (void)options;
    throw std::runtime_error("gles: this build has no OpenGL ES backend (src/rhi/CMakeLists.txt, OPENBL_RHI_OPENGL)");
#endif
}

} // namespace openbl::rhi
