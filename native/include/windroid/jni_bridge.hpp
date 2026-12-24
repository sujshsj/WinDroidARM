#pragma once

#include "windroid/compatibility_db.hpp"
#include "windroid/display_input.hpp"
#include "windroid/hardware_detector.hpp"
#include "windroid/performance_engine.hpp"
#include "windroid/recovery_manager.hpp"
#include "windroid/resource_manager.hpp"
#include "windroid/session_manager.hpp"
#include "windroid/vm_backends.hpp"
#include "windroid/vulkan_renderer.hpp"

#include <memory>
#include <mutex>
#include <string>

namespace windroid {

// Unified native engine facade owned by JNI (on Android) or direct callers (in tests).
class NativeCoreEngine {
public:
    NativeCoreEngine();
    ~NativeCoreEngine();

    HardwareInfo ScanDevice(const std::string& storagePath = "/data");
    GpuInfo ProbeVulkan();
    CompatibilityReport EvaluateCompatibility();

    ErrorInfo InitializeGraphics(bool enableValidation = false);
    ErrorInfo AttachSurface(void* nativeWindow, uint32_t width, uint32_t height);
    ErrorInfo ResizeSurface(uint32_t width, uint32_t height);
    void DetachSurface();
    ErrorInfo RenderFrame();
    void ShutdownGraphics();

    ErrorInfo ConfigureAndStartVm(const VmConfig& config);
    ErrorInfo PauseVm();
    ErrorInfo ResumeVm();
    ErrorInfo ShutdownVm();

    bool PushInput(const InputEvent& event);
    void SetThermalState(ThermalState state);

    std::string GetFullReportJson() const;
    std::string GetRecentLogs(size_t maxEntries = 200) const;
    void ClearLogs();

    ResourceManager& Resources() { return resourceManager_; }
    PerformanceEngine& Performance() { return perfEngine_; }
    SessionManager& Session() { return sessionManager_; }
    RecoveryManager& Recovery() { return recoveryManager_; }
    DisplayBuffer& Display() { return displayBuffer_; }
    InputEventQueue& Input() { return inputQueue_; }
    BackendRegistry& Backends() { return backendRegistry_; }
    CompatibilityDatabase& CompatDb() { return compatDb_; }

    HardwareInfo LastHardwareInfo() const;
    void UpdateHardwareInfo(const HardwareInfo& hw);
    GpuInfo LastGpuInfo() const;

private:
    mutable std::mutex stateMutex_;
    HardwareInfo lastHw_;
    GpuInfo lastGpu_;
    CompatibilityReport lastCompat_;

    ResourceManager resourceManager_;
    PerformanceEngine perfEngine_;
    SessionManager sessionManager_;
    RecoveryManager recoveryManager_;
    DisplayBuffer displayBuffer_;
    InputEventQueue inputQueue_;
    CompatibilityDatabase compatDb_;
    BackendRegistry backendRegistry_;
    IVmBackend* activeBackend_ = nullptr;
    VulkanRenderer renderer_;
};

} // namespace windroid
