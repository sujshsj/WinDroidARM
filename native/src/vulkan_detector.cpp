#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include "windroid/json_util.hpp"
#include "windroid/logger.hpp"
#include "windroid/vulkan_detector.hpp"

#include <cstring>
#include <dlfcn.h>
#include <sstream>
#include <vector>

namespace windroid {
namespace {

const char* DeviceTypeName(VkPhysicalDeviceType t) {
    switch (t) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return "DISCRETE_GPU";
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "INTEGRATED_GPU";
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return "VIRTUAL_GPU";
        case VK_PHYSICAL_DEVICE_TYPE_CPU: return "CPU";
        default: return "OTHER";
    }
}

void* OpenVulkanLib() {
#ifdef __ANDROID__
    return dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
#else
    void* lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!lib) lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    return lib;
#endif
}

} // namespace

std::string VulkanDetector::FormatApiVersion(uint32_t version) {
    if (version == 0) return "0.0.0";
    std::ostringstream oss;
    oss << VK_API_VERSION_MAJOR(version) << "."
        << VK_API_VERSION_MINOR(version) << "."
        << VK_API_VERSION_PATCH(version);
    return oss.str();
}

std::string VulkanDetector::VendorIdToName(uint32_t vendorId) {
    switch (vendorId) {
        case 0x5143: return "Qualcomm (Adreno)";
        case 0x13B5: return "Arm (Mali / Immortalis)";
        case 0x144D: return "Samsung (Xclipse)";
        case 0x1002: return "AMD";
        case 0x10DE: return "NVIDIA";
        case 0x8086: return "Intel";
        case 0x1010: return "Imagination (PowerVR)";
        case 0x10005: return "Mesa (llvmpipe/Lavapipe)";
        default: {
            std::ostringstream oss;
            oss << "Vendor 0x" << std::hex << vendorId;
            return oss.str();
        }
    }
}

GpuInfo VulkanDetector::Detect() {
    GpuInfo info;
    void* lib = OpenVulkanLib();
    if (!lib) {
        info.errorDetail = "Failed to dlopen libvulkan: " + std::string(dlerror() ? dlerror() : "unknown error");
        return info;
    }
    info.vulkanLibraryLoaded = true;

    auto closeLib = [&]() { dlclose(lib); };
    auto getInstProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
    if (!getInstProc) {
        info.errorDetail = "vkGetInstanceProcAddr symbol missing from libvulkan";
        closeLib();
        return info;
    }

    auto enumVersion = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(getInstProc(nullptr, "vkEnumerateInstanceVersion"));
    if (enumVersion) {
        uint32_t ver = 0;
        if (enumVersion(&ver) == VK_SUCCESS) {
            info.instanceApiVersion = ver;
        }
    } else {
        info.instanceApiVersion = VK_API_VERSION_1_0;
    }

    auto enumInstExt = reinterpret_cast<PFN_vkEnumerateInstanceExtensionProperties>(
        getInstProc(nullptr, "vkEnumerateInstanceExtensionProperties"));
    if (enumInstExt) {
        uint32_t count = 0;
        if (enumInstExt(nullptr, &count, nullptr) == VK_SUCCESS && count > 0) {
            std::vector<VkExtensionProperties> exts(count);
            if (enumInstExt(nullptr, &count, exts.data()) == VK_SUCCESS) {
                for (const auto& e : exts) {
                    if (std::strcmp(e.extensionName, "VK_KHR_android_surface") == 0) {
                        info.hasAndroidSurfaceExtension = true;
                    }
                }
            }
        }
    }

    auto createInst = reinterpret_cast<PFN_vkCreateInstance>(getInstProc(nullptr, "vkCreateInstance"));
    if (!createInst) {
        info.errorDetail = "vkCreateInstance symbol missing";
        closeLib();
        return info;
    }

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "WinDroidARM-Probe";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "WinDroidCore";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo instInfo{};
    instInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instInfo.pApplicationInfo = &appInfo;

    VkInstance instance = VK_NULL_HANDLE;
    VkResult res = createInst(&instInfo, nullptr, &instance);
    if (res != VK_SUCCESS || instance == VK_NULL_HANDLE) {
        info.errorDetail = "vkCreateInstance failed with VkResult=" + std::to_string(res);
        closeLib();
        return info;
    }

    auto destroyInst = reinterpret_cast<PFN_vkDestroyInstance>(getInstProc(instance, "vkDestroyInstance"));
    auto enumPhys = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(getInstProc(instance, "vkEnumeratePhysicalDevices"));
    auto getProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(getInstProc(instance, "vkGetPhysicalDeviceProperties"));
    auto getQueues = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
        getInstProc(instance, "vkGetPhysicalDeviceQueueFamilyProperties"));
    auto enumDevExt = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
        getInstProc(instance, "vkEnumerateDeviceExtensionProperties"));

    if (enumPhys && getProps && getQueues && enumDevExt) {
        uint32_t devCount = 0;
        if (enumPhys(instance, &devCount, nullptr) == VK_SUCCESS && devCount > 0) {
            std::vector<VkPhysicalDevice> devs(devCount);
            if (enumPhys(instance, &devCount, devs.data()) == VK_SUCCESS) {
                auto score = [&](VkPhysicalDevice d) {
                    VkPhysicalDeviceProperties p{};
                    getProps(d, &p);
                    switch (p.deviceType) {
                        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return 400;
                        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 300;
                        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return 200;
                        case VK_PHYSICAL_DEVICE_TYPE_CPU: return 100;
                        default: return 50;
                    }
                };
                VkPhysicalDevice best = devs[0];
                int bestScore = score(best);
                for (size_t i = 1; i < devs.size(); ++i) {
                    int s = score(devs[i]);
                    if (s > bestScore) {
                        best = devs[i];
                        bestScore = s;
                    }
                }

                VkPhysicalDeviceProperties props{};
                getProps(best, &props);
                info.vulkanSupported = true;
                info.deviceApiVersion = props.apiVersion;
                info.driverVersion = props.driverVersion;
                info.vendorId = props.vendorID;
                info.deviceId = props.deviceID;
                info.deviceName = props.deviceName;
                info.vendorName = VendorIdToName(props.vendorID);
                info.deviceType = DeviceTypeName(props.deviceType);
                info.maxImageDimension2D = props.limits.maxImageDimension2D;

                uint32_t qCount = 0;
                getQueues(best, &qCount, nullptr);
                if (qCount > 0) {
                    std::vector<VkQueueFamilyProperties> queues(qCount);
                    getQueues(best, &qCount, queues.data());
                    for (const auto& q : queues) {
                        if ((q.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0) {
                            info.hasGraphicsQueue = true;
                            break;
                        }
                    }
                }

                uint32_t extCount = 0;
                if (enumDevExt(best, nullptr, &extCount, nullptr) == VK_SUCCESS && extCount > 0) {
                    std::vector<VkExtensionProperties> exts(extCount);
                    if (enumDevExt(best, nullptr, &extCount, exts.data()) == VK_SUCCESS) {
                        for (const auto& e : exts) {
                            info.extensions.emplace_back(e.extensionName);
                            if (std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
                                info.hasSwapchainExtension = true;
                            } else if (std::strcmp(e.extensionName, "VK_ANDROID_external_memory_android_hardware_buffer") == 0) {
                                info.hasAhbExternalMemory = true;
                            } else if (std::strcmp(e.extensionName, "VK_KHR_external_memory_fd") == 0) {
                                info.hasExternalMemoryFd = true;
                            }
                        }
                    }
                }
            }
        } else {
            info.errorDetail = "No Vulkan physical devices enumerated";
        }
    } else {
        info.errorDetail = "Core Vulkan enumeration symbols unavailable";
    }

    if (destroyInst) destroyInst(instance, nullptr);
    closeLib();
    return info;
}

std::string VulkanDetector::ToJson(const GpuInfo& gpu) {
    std::ostringstream oss;
    oss << "{"
        << "\"vulkanLibraryLoaded\":" << (gpu.vulkanLibraryLoaded ? "true" : "false") << ","
        << "\"vulkanSupported\":" << (gpu.vulkanSupported ? "true" : "false") << ","
        << "\"instanceApiVersion\":" << json::Quote(FormatApiVersion(gpu.instanceApiVersion)) << ","
        << "\"deviceApiVersion\":" << json::Quote(FormatApiVersion(gpu.deviceApiVersion)) << ","
        << "\"driverVersion\":" << gpu.driverVersion << ","
        << "\"vendorId\":" << gpu.vendorId << ","
        << "\"deviceId\":" << gpu.deviceId << ","
        << "\"deviceName\":" << json::Quote(gpu.deviceName) << ","
        << "\"vendorName\":" << json::Quote(gpu.vendorName) << ","
        << "\"deviceType\":" << json::Quote(gpu.deviceType) << ","
        << "\"maxImageDimension2D\":" << gpu.maxImageDimension2D << ","
        << "\"hasGraphicsQueue\":" << (gpu.hasGraphicsQueue ? "true" : "false") << ","
        << "\"hasSwapchainExtension\":" << (gpu.hasSwapchainExtension ? "true" : "false") << ","
        << "\"hasAndroidSurfaceExtension\":" << (gpu.hasAndroidSurfaceExtension ? "true" : "false") << ","
        << "\"hasAhbExternalMemory\":" << (gpu.hasAhbExternalMemory ? "true" : "false") << ","
        << "\"hasExternalMemoryFd\":" << (gpu.hasExternalMemoryFd ? "true" : "false") << ","
        << "\"extensionCount\":" << gpu.extensions.size() << ","
        << "\"errorDetail\":" << json::Quote(gpu.errorDetail)
        << "}";
    return oss.str();
}

} // namespace windroid
