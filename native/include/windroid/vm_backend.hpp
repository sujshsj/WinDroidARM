#pragma once

#include "windroid/display_input.hpp"
#include "windroid/hardware_detector.hpp"
#include "windroid/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace windroid {

struct VmConfig {
    std::string vmName = "win11-arm64";
    uint32_t vcpuCount = 2;
    uint64_t memoryMb = 4096;
    uint64_t diskSizeGb = 32;
    std::string isoPath;
    std::string diskImagePath;
    std::string firmwarePath; // Optional path to legitimate ARM64 UEFI firmware (never pirated/extracted)
    bool enableSecureBoot = true;
    bool enableTpm2 = true;
    bool enableNetworking = true;
    bool enableAudio = false;
    bool enableVirtioGpu2d = true;
    bool enableExperimental3d = false; // Must stay false unless signed WDDM driver is verified
    uint32_t displayWidth = 1280;
    uint32_t displayHeight = 720;
    BackendType preferredBackend = BackendType::NONE;
};

struct VmBackendInfo {
    BackendType type = BackendType::NONE;
    std::string name;
    BackendAvailability availability = BackendAvailability::NOT_AVAILABLE;
    CapabilityStatus capabilityStatus = CapabilityStatus::UNKNOWN;
    bool supportsUefi = false;
    bool supportsSecureBoot = false;
    bool supportsTpm2 = false;
    bool supportsPauseResume = false;
    bool supportsDisplay2d = false;
    bool supportsGuest3d = false;
    std::string reason;
    std::string evidence;
    std::vector<std::string> missingPrerequisites;
};

class IVmBackend {
public:
    virtual ~IVmBackend() = default;

    virtual BackendType Type() const = 0;
    virtual std::string Name() const = 0;
    virtual VmBackendInfo Probe(const HardwareInfo& hw) const = 0;

    virtual ErrorInfo Configure(const VmConfig& config) = 0;
    virtual ErrorInfo Start() = 0;
    virtual ErrorInfo Pause() = 0;
    virtual ErrorInfo Resume() = 0;
    virtual ErrorInfo Shutdown() = 0;
    virtual ErrorInfo SendInput(const InputEvent& event) = 0;

    virtual VmState State() const = 0;
    virtual std::string LastError() const = 0;
};

ErrorInfo ValidateVmConfig(const VmConfig& config, const HardwareInfo& hw);
std::string VmBackendInfoToJson(const VmBackendInfo& info);

} // namespace windroid
