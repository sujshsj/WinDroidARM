#pragma once

#include "windroid/compatibility_db.hpp"
#include "windroid/display_input.hpp"
#include "windroid/performance_engine.hpp"
#include "windroid/resource_manager.hpp"
#include "windroid/types.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace windroid {

struct RendererStatus {
    bool initialized = false;
    bool surfaceAttached = false;
    bool hasGuestFrame = false;
    uint32_t swapchainWidth = 0;
    uint32_t swapchainHeight = 0;
    std::string selectedGpuName;
    std::string apiVersion;
    uint64_t framesPresented = 0;
    uint64_t swapchainRecreations = 0;
    std::string lastError;
};

// M0 Vulkan host renderer: dynamically loads libvulkan.so and binds ANativeWindow on Android.
// Keeps host presentation cleanly separated from guest WDDM 3D acceleration.
class VulkanRenderer {
public:
    explicit VulkanRenderer(
        ResourceManager& resourceManager,
        PerformanceEngine& perfEngine,
        DisplayBuffer& displayBuffer);
    ~VulkanRenderer();

    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;

    ErrorInfo Initialize(bool enableValidation = false);
    ErrorInfo AttachSurface(void* nativeWindowHandle, uint32_t width, uint32_t height);
    ErrorInfo ResizeSurface(uint32_t width, uint32_t height);
    void DetachSurface();

    // Renders either the latest guest 2D framebuffer or the neutral M0 diagnostic grid.
    ErrorInfo RenderFrame();
    void Shutdown();

    RendererStatus Status() const;
    static std::string StatusToJson(const RendererStatus& status);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    ResourceManager& resourceManager_;
    PerformanceEngine& perfEngine_;
    DisplayBuffer& displayBuffer_;
    mutable std::mutex mutex_;
};

} // namespace windroid
