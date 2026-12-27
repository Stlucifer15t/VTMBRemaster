// Does the Vulkan driver on this phone make the GLES backend unnecessary?
// docs/ANDROID_GLES.md §1.1 and §10's last questions.
//
// The backend takes a physical device with Vulkan 1.3, or Vulkan 1.1 plus
// VK_KHR_dynamic_rendering and VK_KHR_synchronization2, and treats BC textures
// as optional (src/rhi/vulkan/vulkan_device.cpp), so those are what is probed
// here — plus whether the driver will accept them at vkCreateDevice time.
// vulkan_driver.txt in the user folder names an imported driver to probe
// instead of the system loader (§1.2). Nothing is drawn and no surface is made:
// a device is created only to answer.
//
// Every entry point comes from vkGetInstanceProcAddr, and the loader is opened at
// run time, so this needs no Vulkan link dependency and says plainly that the
// phone has no Vulkan rather than failing to start.

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#if defined(OPENBL_HAVE_VULKAN_HEADERS)
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#endif

namespace openbl::probe {
namespace {

#if defined(OPENBL_HAVE_VULKAN_HEADERS)

std::string version(std::uint32_t v) {
    return std::to_string(VK_VERSION_MAJOR(v)) + "." + std::to_string(VK_VERSION_MINOR(v)) + "." +
           std::to_string(VK_VERSION_PATCH(v));
}

void* load_loader(const std::string& driver_path) {
    if (!driver_path.empty()) {
        // An imported driver named in vulkan_driver.txt (probe/main.cpp, §1.2).
        void* handle = dlopen(driver_path.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (handle) {
            std::cout << "vk: imported driver " << driver_path << ": loaded\n";
            return handle;
        }
        const char* error = dlerror();
        std::cout << "vk: imported driver " << driver_path << ": FAILED: " << (error ? error : "unknown") << "\n";
    }
#if defined(_WIN32)
    const char* const names[] = {"vulkan-1.dll"};
#else
    const char* const names[] = {"libvulkan.so.1", "libvulkan.so"};
#endif
    for (const char* name : names) {
        if (void* handle = dlopen(name, RTLD_NOW | RTLD_LOCAL)) {
            std::cout << "vk: loaded " << name << "\n";
            return handle;
        }
    }
    return nullptr;
}

bool has(const std::vector<std::string>& names, const char* name) {
    for (const std::string& n : names) {
        if (n == name) {
            return true;
        }
    }
    return false;
}

void print_extensions(const char* label, const std::vector<std::string>& names) {
    std::cout << "vk: " << label << " has " << names.size() << " extensions\n";
    for (const std::string& name : names) {
        std::cout << "vk ext: " << name << "\n";
    }
}

// The two enumerations differ only in their first argument, so each has its own
// little wrapper rather than a template nobody can read.
std::vector<std::string> fill(std::uint32_t count, std::vector<VkExtensionProperties>& props) {
    std::vector<std::string> names;
    names.reserve(count);
    (void)count;
    for (const VkExtensionProperties& p : props) {
        names.emplace_back(p.extensionName);
    }
    return names;
}

// VkExtensionProperties is a plain struct (a name and a version), so it needs no
// sType; clearing the name keeps a short count from reading old bytes.
std::vector<VkExtensionProperties> sized(std::uint32_t count) {
    std::vector<VkExtensionProperties> props(count);
    for (VkExtensionProperties& p : props) {
        p.extensionName[0] = '\0';
        p.specVersion = 0;
    }
    return props;
}

std::vector<std::string> instance_extensions(PFN_vkEnumerateInstanceExtensionProperties enumerate) {
    if (!enumerate) {
        return {};
    }
    std::uint32_t count = 0;
    if (enumerate(nullptr, &count, nullptr) != VK_SUCCESS) {
        std::cout << "vk: instance extensions could not be enumerated\n";
        return {};
    }
    std::vector<VkExtensionProperties> props = sized(count);
    if (enumerate(nullptr, &count, props.data()) != VK_SUCCESS) {
        return {};
    }
    return fill(count, props);
}

std::vector<std::string> device_extensions(PFN_vkEnumerateDeviceExtensionProperties enumerate,
                                           VkPhysicalDevice physical) {
    if (!enumerate) {
        return {};
    }
    std::uint32_t count = 0;
    if (enumerate(physical, nullptr, &count, nullptr) != VK_SUCCESS) {
        std::cout << "vk: device extensions could not be enumerated\n";
        return {};
    }
    std::vector<VkExtensionProperties> props = sized(count);
    if (enumerate(physical, nullptr, &count, props.data()) != VK_SUCCESS) {
        return {};
    }
    return fill(count, props);
}

#else // no Vulkan headers

void no_vulkan_headers() {}

#endif

} // namespace

void log_vulkan_support(const std::string& driver_path) {
#if !defined(OPENBL_HAVE_VULKAN_HEADERS)
    std::cout << "vk: this build has no Vulkan headers, so the driver was not probed (docs/ANDROID_GLES.md §1.1)\n";
#else
    std::cout << "--- Vulkan probe ---\n";
    void* loader = load_loader(driver_path);
    if (!loader) {
        std::cout << "vk: no Vulkan loader on this device, so only GLES is possible\n";
        return;
    }
    auto* get_proc_addr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(loader, "vkGetInstanceProcAddr"));
    if (!get_proc_addr) {
        std::cout << "vk: the loader has no vkGetInstanceProcAddr\n";
        return;
    }
    const auto instance_proc = [get_proc_addr](const char* name) {
        return reinterpret_cast<PFN_vkVoidFunction>(get_proc_addr(nullptr, name));
    };

    // The loader's instance version. vkEnumerateInstanceVersion is itself 1.1, so
    // its absence says the loader only speaks 1.0.
    std::uint32_t api_version = VK_API_VERSION_1_0;
    if (auto* enumerate_instance_version =
            reinterpret_cast<PFN_vkEnumerateInstanceVersion>(instance_proc("vkEnumerateInstanceVersion"))) {
        enumerate_instance_version(&api_version);
    }
    std::cout << "vk: instance version " << version(api_version) << "\n";

    std::vector<std::string> instance_names = instance_extensions(
        reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
            instance_proc("vkEnumerateInstanceExtensionProperties")));
    print_extensions("the instance", instance_names);

    std::vector<const char*> enabled;
    if (has(instance_names, VK_KHR_SURFACE_EXTENSION_NAME)) {
        enabled.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    }
    if (api_version < VK_API_VERSION_1_1 &&
        has(instance_names, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME)) {
        enabled.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
    }
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "VTMBProbe";
    app.pEngineName = "OpenBL";
    app.apiVersion = api_version;
    VkInstanceCreateInfo create{};
    create.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    create.pApplicationInfo = &app;
    create.enabledExtensionCount = static_cast<std::uint32_t>(enabled.size());
    create.ppEnabledExtensionNames = enabled.data();
    auto* create_instance = reinterpret_cast<PFN_vkCreateInstance>(instance_proc("vkCreateInstance"));
    VkInstance instance = VK_NULL_HANDLE;
    if (!create_instance || create_instance(&create, nullptr, &instance) != VK_SUCCESS || instance == VK_NULL_HANDLE) {
        std::cout << "vk: vkCreateInstance failed, so a Vulkan path is out here anyway\n";
        return;
    }
    const auto device_proc = [get_proc_addr, instance](const char* name) {
        return reinterpret_cast<PFN_vkVoidFunction>(get_proc_addr(instance, name));
    };
    auto* enumerate_physical = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(device_proc("vkEnumeratePhysicalDevices"));
    std::uint32_t count = 0;
    if (!enumerate_physical || enumerate_physical(instance, &count, nullptr) != VK_SUCCESS || count == 0) {
        std::cout << "vk: no physical devices\n";
        return;
    }
    std::vector<VkPhysicalDevice> devices(count);
    enumerate_physical(instance, &count, devices.data());
    std::cout << "vk: " << devices.size() << " physical device(s)\n";

    auto* get_properties =
        reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(device_proc("vkGetPhysicalDeviceProperties"));
    auto* get_features2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(device_proc("vkGetPhysicalDeviceFeatures2"));
    auto* get_format_properties =
        reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(device_proc("vkGetPhysicalDeviceFormatProperties"));
    auto* enumerate_device_extensions =
        reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(device_proc("vkEnumerateDeviceExtensionProperties"));
    auto* create_device = reinterpret_cast<PFN_vkCreateDevice>(device_proc("vkCreateDevice"));
    auto* destroy_device = reinterpret_cast<PFN_vkDestroyDevice>(device_proc("vkDestroyDevice"));
    auto* destroy_instance = reinterpret_cast<PFN_vkDestroyInstance>(device_proc("vkDestroyInstance"));
    if (!get_properties) {
        std::cout << "vk: the loader is missing vkGetPhysicalDeviceProperties\n";
        return;
    }

    for (VkPhysicalDevice physical : devices) {
        VkPhysicalDeviceProperties props{};
        get_properties(physical, &props);
        std::cout << "vk: device \"" << props.deviceName << "\" type " << static_cast<int>(props.deviceType) << " api "
                  << version(props.apiVersion) << " driver " << props.driverVersion << " vendor 0x" << std::hex
                  << props.vendorID << std::dec << "\n";
        if (props.apiVersion < VK_API_VERSION_1_1) {
            std::cout << "vk: below Vulkan 1.1, so the port's GLES floor (§6) is the only way\n";
        }

        const std::vector<std::string> extensions = device_extensions(enumerate_device_extensions, physical);
        print_extensions("this device", extensions);
        const bool dynamic_rendering = has(extensions, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
        const bool synchronization2 = has(extensions, VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
        const bool swapchain = has(extensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        const bool at_13 = props.apiVersion >= VK_API_VERSION_1_3; // The features are core there.
        std::cout << "vk wants VK_KHR_dynamic_rendering: " << (dynamic_rendering || at_13 ? "yes" : "no") << "\n";
        std::cout << "vk wants VK_KHR_synchronization2: " << (synchronization2 || at_13 ? "yes" : "no") << "\n";
        std::cout << "vk wants VK_KHR_swapchain: " << (swapchain ? "yes" : "no") << "\n";

        VkPhysicalDeviceVulkan13Features f13{};
        f13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
        VkPhysicalDeviceFeatures2 f2{};
        f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        f2.pNext = &f13;
        if (get_features2) {
            get_features2(physical, &f2);
        }
        std::cout << "vk: textureCompressionBC " << (f2.features.textureCompressionBC ? "yes" : "no")
                  << " (optional: without it DXT is decoded to RGBA8, render/texture_upload.cpp)\n";
        std::cout << "vk: Vulkan 1.3 features dynamicRendering " << (f13.dynamicRendering ? "yes" : "no")
                  << ", synchronization2 " << (f13.synchronization2 ? "yes" : "no") << "\n";
        if (get_format_properties) {
            struct Ask {
                VkFormat format;
                const char* name;
            };
            static constexpr Ask asks[] = {
                {VK_FORMAT_BC1_RGBA_UNORM_BLOCK, "BC1"},
                {VK_FORMAT_BC3_UNORM_BLOCK, "BC3"},
                {VK_FORMAT_BC7_UNORM_BLOCK, "BC7"},
                {VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, "ETC2"},
                {VK_FORMAT_ASTC_4x4_UNORM_BLOCK, "ASTC 4x4"},
                {VK_FORMAT_D32_SFLOAT, "D32 depth"},
                {VK_FORMAT_R16G16B16A16_SFLOAT, "RGBA16 float"},
            };
            for (const Ask& ask : asks) {
                VkFormatProperties fp{};
                get_format_properties(physical, ask.format, &fp);
                std::cout << "vk format " << ask.name << ": linear 0x" << std::hex << fp.linearTilingFeatures
                          << ", optimal 0x" << fp.optimalTilingFeatures << std::dec << "\n";
            }
        }

        // §1.1's question, answered directly: does the driver let a device be
        // made with the two features the backend records with, on a 1.1 core?
        if (create_device && (dynamic_rendering || synchronization2) && swapchain) {
            std::vector<const char*> wanted;
            if (dynamic_rendering) {
                wanted.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
            }
            if (synchronization2) {
                wanted.push_back(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME);
            }
            wanted.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            float priority = 1.0f;
            VkDeviceQueueCreateInfo queue{};
            queue.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            queue.queueFamilyIndex = 0;
            queue.queueCount = 1;
            queue.pQueuePriorities = &priority;
            VkDeviceCreateInfo create_dev{};
            create_dev.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
            create_dev.queueCreateInfoCount = 1;
            create_dev.pQueueCreateInfos = &queue;
            create_dev.enabledExtensionCount = static_cast<std::uint32_t>(wanted.size());
            create_dev.ppEnabledExtensionNames = wanted.data();
            VkDevice device = VK_NULL_HANDLE;
            const VkResult result = create_device(physical, &create_dev, nullptr, &device);
            std::cout << "vk: a device with " << wanted.size() << " extensions: "
                      << (result == VK_SUCCESS ? "CREATED, so §1.1's cheaper route is open" : "refused") << " (result "
                      << result << ")\n";
            if (result == VK_SUCCESS && destroy_device) {
                destroy_device(device, nullptr);
            }
        }
    }
    if (destroy_instance) {
        destroy_instance(instance, nullptr);
    }
    std::cout << "--- end of the Vulkan probe ---\n";
#endif
}

} // namespace openbl::probe
