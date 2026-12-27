// The OpenGL ES backend (docs/ANDROID_GLES.md).
//
// Milestone 1 is the smallest thing that can be believed from a phone log: a
// context, what the driver says it can do, a frame cleared and presented, and a
// readback for screenshots. Everything else throws by name, so that a build of
// the game on Android fails with the milestone it is missing rather than
// drawing something quietly wrong.
//
// The context itself belongs to the platform layer (platform::GlesContext): SDL
// owns EGL, the config and the surface, and Android owns when the surface comes
// and goes. This file is only GL.

#include "openbl/rhi/opengl.hpp"

#include "openbl/platform/window.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(OPENBL_HAVE_GLES)
#include <GLES3/gl3.h>
#endif

namespace openbl::rhi {
namespace {

#if defined(OPENBL_HAVE_GLES)

[[noreturn]] void unimplemented(const char* what) {
    throw std::runtime_error(std::string("gles: ") + what +
                             " is not implemented yet (docs/ANDROID_GLES.md §9 says which milestone brings it)");
}

const char* str_or_none(const GLubyte* s) {
    return s ? reinterpret_cast<const char*>(s) : "(none)";
}

void log_string(const char* label, GLenum name) {
    std::cout << "gles: " << label << ": " << str_or_none(glGetString(name)) << "\n";
}

// One integer limit, printed the same way every time so a log can be grepped.
void log_limit(const char* name, GLenum pname) {
    GLint value = 0;
    glGetIntegerv(pname, &value);
    std::cout << "gles limit " << name << " = " << value << "\n";
}

// Answers, in the log, the questions docs/ANDROID_GLES.md §10 leaves open. The
// extension names are the ones the plan turns on; each is one line.
void log_extensions() {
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
    // What each of these decides (the § number is the section of the plan).
    struct Question {
        const char* extension;
        const char* decides;
    };
    static constexpr Question questions[] = {
        {"GL_EXT_clip_control", "§4.3 reversed depth and the y flip come free"},
        {"GL_EXT_color_buffer_float", "§3 RGBA16_Float render targets, so tone mapping is possible"},
        {"GL_EXT_color_buffer_half_float", "§3 the half of the same"},
        {"GL_OES_texture_float_linear", "§5 filtering a float table (nearest alone is enough)"},
        {"GL_EXT_texture_format_BGRA8888", "§4.5 BGRA VTFs uploaded without a CPU swap"},
        {"GL_EXT_texture_compression_s3tc", "§4.5 BC1-3 straight to the GPU, no decode"},
        {"GL_EXT_texture_compression_rgtc", "§4.5 BC4/5 (a single-channel lightmap)"},
        {"GL_OES_texture_compression_astc", "§4.5 a transcode target that fits memory"},
        {"GL_EXT_texture_filter_anisotropic", "§3 the sampler's max_anisotropy"},
        {"GL_EXT_buffer_storage", "§3 persistent mapping of the per-frame rings"},
        {"GL_OES_vertex_array_object", "§3 vertex-array objects (core in ES 3.0, named here anyway)"},
    };
    for (const Question& q : questions) {
        std::cout << "gles has " << q.extension << ": " << (has(q.extension) ? "yes" : "no") << " (" << q.decides << ")\n";
    }
    // The version string says 3.x, but a device that is only ES 3.0 changes the
    // plan (§6), so say it as a number too.
    GLint major = 0;
    GLint minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    std::cout << "gles: context version " << major << "." << minor << "\n";
    std::cout << "gles needs ES3_1 for SSBOs: " << (major > 3 || (major == 3 && minor >= 1) ? "have it" : "NOT AVAILABLE")
              << "\n";
}

void log_limits() {
    log_limit("MAX_TEXTURE_SIZE", GL_MAX_TEXTURE_SIZE);
    log_limit("MAX_CUBE_MAP_TEXTURE_SIZE", GL_MAX_CUBE_MAP_TEXTURE_SIZE);
    log_limit("MAX_3D_TEXTURE_SIZE", GL_MAX_3D_TEXTURE_SIZE);
    log_limit("MAX_ARRAY_TEXTURE_LAYERS", GL_MAX_ARRAY_TEXTURE_LAYERS);
    log_limit("MAX_RENDERBUFFER_SIZE", GL_MAX_RENDERBUFFER_SIZE);
    // §6 consequence 2: the glass variant asks for 7 + 4 + 4 = 15 units
    // (src/render/world_renderer.cpp:1037, 1055).
    log_limit("MAX_TEXTURE_IMAGE_UNITS", GL_MAX_TEXTURE_IMAGE_UNITS);
    log_limit("MAX_VERTEX_TEXTURE_IMAGE_UNITS", GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS);
    log_limit("MAX_COMBINED_TEXTURE_IMAGE_UNITS", GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS);
    log_limit("MAX_VERTEX_ATTRIBS", GL_MAX_VERTEX_ATTRIBS);
    log_limit("MAX_SAMPLES", GL_MAX_SAMPLES);
    log_limit("MAX_DRAW_BUFFERS", GL_MAX_DRAW_BUFFERS);
    log_limit("MAX_COLOR_ATTACHMENTS", GL_MAX_COLOR_ATTACHMENTS);
    // §3: push constants become a uniform block.
    log_limit("MAX_UNIFORM_BLOCK_SIZE", GL_MAX_UNIFORM_BLOCK_SIZE);
    log_limit("MAX_VERTEX_UNIFORM_BLOCKS", GL_MAX_VERTEX_UNIFORM_BLOCKS);
    log_limit("MAX_FRAGMENT_UNIFORM_BLOCKS", GL_MAX_FRAGMENT_UNIFORM_BLOCKS);
    log_limit("MAX_VERTEX_UNIFORM_COMPONENTS", GL_MAX_VERTEX_UNIFORM_COMPONENTS);
    log_limit("MAX_FRAGMENT_UNIFORM_COMPONENTS", GL_MAX_FRAGMENT_UNIFORM_COMPONENTS);
    log_limit("MAX_VERTEX_UNIFORM_VECTORS", GL_MAX_VERTEX_UNIFORM_VECTORS);
    log_limit("MAX_FRAGMENT_UNIFORM_VECTORS", GL_MAX_FRAGMENT_UNIFORM_VECTORS);
    log_limit("MAX_VARYING_COMPONENTS", GL_MAX_VARYING_COMPONENTS);
    log_limit("MAX_VERTEX_OUTPUT_COMPONENTS", GL_MAX_VERTEX_OUTPUT_COMPONENTS);
    log_limit("MAX_FRAGMENT_INPUT_COMPONENTS", GL_MAX_FRAGMENT_INPUT_COMPONENTS);
    log_limit("MAX_TEXTURE_LOD_BIAS", GL_MAX_TEXTURE_LOD_BIAS);
    GLint format = 0;
    GLint type = 0;
    glGetIntegerv(GL_IMPLEMENTATION_COLOR_READ_FORMAT, &format);
    glGetIntegerv(GL_IMPLEMENTATION_COLOR_READ_TYPE, &type);
    std::cout << "gles limit IMPLEMENTATION_COLOR_READ_FORMAT = 0x" << std::hex << format << " TYPE = 0x" << type
              << std::dec << "\n";
}

// Reports a driver refusal instead of letting it show up as a black frame two
// milestones later: on a phone the log is all there is.
bool check_gl(const char* where) {
    bool ok = true;
    for (GLenum error = glGetError(); error != GL_NO_ERROR; error = glGetError()) {
        std::cout << "gles error " << std::hex << "0x" << error << std::dec << " at " << where << "\n";
        ok = false;
    }
    return ok;
}

class GlesCommandList final : public CommandList {
public:
    void set_pipeline(const Pipeline&) override { unimplemented("set_pipeline"); }
    void set_bind_group(const BindGroup&) override { unimplemented("set_bind_group"); }
    void set_vertex_buffer(const Buffer&, std::size_t) override { unimplemented("set_vertex_buffer"); }
    void set_index_buffer(const Buffer&, std::size_t) override { unimplemented("set_index_buffer"); }
    void push_constants(const void*, std::uint32_t) override { unimplemented("push_constants"); }
    ShaderDataRef set_shader_data(const void*, std::size_t) override { unimplemented("set_shader_data"); }
    void bind_shader_data(ShaderDataRef) override { unimplemented("bind_shader_data"); }
    void set_scissor(std::int32_t, std::int32_t, std::uint32_t, std::uint32_t) override {
        unimplemented("set_scissor");
    }
    void draw_indexed(std::uint32_t, std::uint32_t, std::int32_t) override { unimplemented("draw_indexed"); }
    void begin_render_target(const RenderTarget&, const float[]) override { unimplemented("begin_render_target"); }
    void end_render_target() override { unimplemented("end_render_target"); }
    void resume_render_target(const RenderTarget&) override { unimplemented("resume_render_target"); }
    void clear_depth() override { unimplemented("clear_depth"); }
    void copy_to_cube_face(const RenderTarget&, const Texture&, std::uint32_t) override {
        unimplemented("copy_to_cube_face");
    }
    void generate_mips(const Texture&) override { unimplemented("generate_mips"); }

private:
    // record_parallel is deliberately not overridden: the interface's default
    // records the parts one after another, which is a legal implementation and
    // what a GLES context on one thread needs (docs/ANDROID_GLES.md §3).
};

class GlesDevice final : public Device {
public:
    GlesDevice(platform::Window& window, const GlesOptions& options) : context_(window) {
        info_.backend = "gles";
        info_.adapter = str_or_none(glGetString(GL_RENDERER));
        std::cout << "gles: context made on " << window.framebuffer_size().first << "x"
                  << window.framebuffer_size().second << " pixels\n";
        log_string("GL_VERSION", GL_VERSION);
        log_string("GL_VENDOR", GL_VENDOR);
        log_string("GL_RENDERER", GL_RENDERER);
        log_string("GL_SHADING_LANGUAGE_VERSION", GL_SHADING_LANGUAGE_VERSION);
        log_extensions();
        log_limits();
        check_gl("after the context");
        context_.set_swap_interval(options.vsync ? 1 : 0);
        // The one GL call Milestone 1 is allowed to make that changes state:
        // depth writes on, so a clear of GL_DEPTH_BUFFER_BIT means something.
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_GEQUAL); // Reversed depth: the nearer wins (rhi.hpp:150).
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // Textures are not 4-byte row aligned.
    }

    DeviceInfo info() const override { return info_; }

    std::unique_ptr<Buffer> create_buffer(const BufferDesc&, std::span<const std::byte>) override {
        unimplemented("create_buffer");
    }
    std::unique_ptr<Texture> create_texture(const TextureDesc&, std::span<const std::span<const std::byte>>) override {
        unimplemented("create_texture");
    }
    void begin_uploads() override { unimplemented("begin_uploads"); }
    void end_uploads() override { unimplemented("end_uploads"); }
    std::unique_ptr<Sampler> create_sampler(const SamplerDesc&) override { unimplemented("create_sampler"); }
    std::unique_ptr<RenderTarget> create_render_target(std::uint32_t, std::uint32_t, std::uint32_t, bool,
                                                       Format) override {
        unimplemented("create_render_target");
    }
    std::unique_ptr<Pipeline> create_pipeline(const PipelineDesc&) override { unimplemented("create_pipeline"); }
    std::unique_ptr<BindGroup> create_bind_group(const Pipeline&, const Sampler&,
                                                 std::span<const Texture* const>) override {
        unimplemented("create_bind_group");
    }

    CommandList* begin_frame(const FrameDesc& desc) override {
        const auto size = context_.size();
        width_ = size.first;
        height_ = size.second;
        if (width_ == 0 || height_ == 0) {
            // No surface to draw on: paused, or turned round (docs/ANDROID_GLES.md §8).
            return nullptr;
        }
        context_.make_current();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
        glClearColor(desc.clear_color[0], desc.clear_color[1], desc.clear_color[2], desc.clear_color[3]);
        glClearDepthf(1.0f); // The window's depth range; the scene's is reversed (§4.3).
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        return &list_;
    }

    void end_frame() override {
        if (capture_requested_) {
            capture_requested_ = false;
            captured_ = read_back();
        }
        const auto before = std::chrono::steady_clock::now();
        if (!context_.swap_buffers()) {
            if (!swap_warned_) {
                swap_warned_ = true;
                std::cout << "gles: SDL_GL_SwapWindow failed; the surface is gone (a pause or a rotation)\n";
            }
        }
        const auto after = std::chrono::steady_clock::now();
        ++frames_;
        frame_ms_ = std::chrono::duration<double, std::milli>(after - before).count();
        total_ms_ += frame_ms_;
        if (frames_ % 60 == 0) {
            std::cout << "gles: presented " << frames_ << " frames, last " << frame_ms_ << " ms, mean "
                      << total_ms_ / static_cast<double>(frames_) << " ms\n";
            std::cout.flush();
        }
    }

    std::uint32_t frame_width() const override { return width_; }
    std::uint32_t frame_height() const override { return height_; }
    // The window is 8 bits a channel with the shaders encoding gamma
    // themselves, and depth 32-bit float where that is what the config offers.
    Format color_format() const override { return Format::RGBA8_UNorm; }
    Format depth_format() const override { return Format::D32_Float; }

    void set_output_gamma(float) override { unimplemented("set_output_gamma"); }
    void set_msaa(std::uint32_t) override { unimplemented("set_msaa"); }
    std::uint32_t msaa() const override { return 1; }
    void prepare_float_targets(bool) override { unimplemented("prepare_float_targets"); }

    void set_vsync(bool on) override {
        std::cout << "gles: vsync " << (on ? "on" : "off") << " (EGL may still pace to the panel)\n";
        context_.set_swap_interval(on ? 1 : 0);
    }

    // The frame is still in the back buffer when end_frame() comes, so the read
    // happens there and not after the swap, when the driver may have thrown it
    // away (docs/ANDROID_GLES.md §3's request_capture row).
    void request_capture() override { capture_requested_ = true; }

    std::optional<CapturedImage> take_capture() override {
        if (!captured_) {
            return std::nullopt;
        }
        CapturedImage image = std::move(*captured_);
        captured_.reset();
        std::cout << "gles: captured " << image.width << "x" << image.height << "\n";
        return image;
    }

    void wait_idle() override { glFinish(); }

private:
    CapturedImage read_back() {
        CapturedImage image;
        image.width = width_;
        image.height = height_;
        const std::size_t bytes = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4u;
        readback_.resize(bytes);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_), GL_RGBA, GL_UNSIGNED_BYTE,
                     readback_.data());
        if (!check_gl("glReadPixels")) {
            return image;
        }
        // GL's first row is the bottom; CapturedImage wants the top row first.
        image.rgba.resize(bytes);
        const std::size_t row = static_cast<std::size_t>(width_) * 4u;
        for (std::size_t y = 0; y < height_; ++y) {
            std::memcpy(image.rgba.data() + y * row, readback_.data() + (static_cast<std::size_t>(height_) - 1 - y) * row,
                        row);
        }
        return image;
    }

    platform::GlesContext context_;
    DeviceInfo info_;
    GlesCommandList list_;
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    bool swap_warned_ = false;
    bool capture_requested_ = false;
    std::optional<CapturedImage> captured_;
    std::vector<std::uint8_t> readback_;
    std::uint64_t frames_ = 0;
    double frame_ms_ = 0;
    double total_ms_ = 0;
};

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
