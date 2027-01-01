#pragma once

// The OpenGL ES backend (docs/ANDROID_GLES.md). Like openbl/rhi/vulkan.hpp this
// asks for a device on a window the platform layer made; nothing here names a
// GL type, so callers do not need the GL headers.

#include "openbl/rhi/rhi.hpp"

#include <memory>

namespace openbl::platform {
class Window;
}

namespace openbl::rhi {

struct GlesOptions {
    bool vsync = true;
    bool allow_static_world = true;
};

// Makes a context on `window` (whose WindowDesc must ask for
// GraphicsApi::OpenGLES) and reports what the driver can do on stdout, which is
// where the program's log goes (platform::log_without_terminal).
// Throws std::runtime_error when there is no GLES 3.0, or when the backend was
// not built: src/rhi/CMakeLists.txt compiles it only with OPENBL_RHI_OPENGL.
std::unique_ptr<Device> create_gles_device(platform::Window& window, const GlesOptions& options = {});

} // namespace openbl::rhi
