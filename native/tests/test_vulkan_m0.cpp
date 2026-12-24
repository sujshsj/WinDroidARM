#include "test_framework.hpp"
#include "windroid/jni_bridge.hpp"
#include "windroid/shaders_spv.hpp"
#include "windroid/vulkan_detector.hpp"

int main() {
    using namespace windroid;

    // Verify compiled SPIR-V shaders embedded cleanly
    W_CHECK(shaders::kFullscreenQuadVertSpvSizeBytes >= 16);
    W_CHECK(shaders::kFullscreenQuadVertSpv[0] == 0x07230203u);
    W_CHECK(shaders::kFramebufferBlitFragSpvSizeBytes >= 16);
    W_CHECK(shaders::kFramebufferBlitFragSpv[0] == 0x07230203u);

    // Format helpers
    W_CHECK(VulkanDetector::FormatApiVersion((1u << 22) | (3u << 12) | 275u) == "1.3.275");
    W_CHECK(VulkanDetector::VendorIdToName(0x5143) == "Qualcomm (Adreno)");
    W_CHECK(VulkanDetector::VendorIdToName(0x13B5) == "Arm (Mali / Immortalis)");

    // Run real host Vulkan probe (safe whether GPU/driver exists or not in headless VM)
    NativeCoreEngine engine;
    auto hw = engine.ScanDevice("/tmp");
    auto gpu = engine.ProbeVulkan();
    auto compat = engine.EvaluateCompatibility();
    W_CHECK(!hw.cpuArchitecture.empty());
    W_CHECK(hw.cpuCoreCount >= 1);
    W_CHECK(hw.totalRamBytes > 0);
    W_CHECK(compat.windowsBootStatus == CapabilityStatus::UNKNOWN);
    W_CHECK(compat.guestGpuAccelStatus == CapabilityStatus::UNKNOWN);

    // Ensure JSON serialization produces well-formed non-empty output
    const std::string report = engine.GetFullReportJson();
    W_CHECK(report.find("\"hardware\":") != std::string::npos);
    W_CHECK(report.find("\"backends\":") != std::string::npos);
    W_CHECK(report.find("\"renderer\":") != std::string::npos);

    // Calling AttachSurface on Linux host must honestly report NOT_AVAILABLE without crashing.
    if (gpu.vulkanSupported) {
        auto initErr = engine.InitializeGraphics(false);
        if (initErr.Ok()) {
            auto attErr = engine.AttachSurface(nullptr, 640, 480);
            W_CHECK(!attErr.Ok());
            engine.ShutdownGraphics();
        }
    } else {
        auto initErr = engine.InitializeGraphics(false);
        W_CHECK(!initErr.Ok());
    }
    W_CHECK(!engine.Resources().HasLeaks());

    return wtest::Summary("test_vulkan_m0");
}
