#pragma once

#include "openbl/rhi/rhi.hpp"

#include <memory>
#include <string>

namespace openbl::platform {
class Window;
}

namespace openbl::rhi {

struct VulkanOptions {
    // Enables VK_LAYER_KHRONOS_validation if it is installed.
    bool validation = false;
    bool vsync = true;
    // A Vulkan loader/driver library to load instead of the system one (an
    // imported driver: a PanVK build for Mali, say). Empty: the system loader.
    // SDL is told to use the same library for the window's surface.
    std::string driver_path;
};

// Throws std::runtime_error if no suitable Vulkan 1.1 device is available:
// Vulkan 1.3 core, or 1.1 with VK_KHR_dynamic_rendering and
// VK_KHR_synchronization2, and BC textures only when the device has them
// (Device::supports_format).
std::unique_ptr<Device> create_vulkan_device(platform::Window& window, const VulkanOptions& options);

} // namespace openbl::rhi
