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

struct VmmCapabilityDescriptor {
    std::string backendId;
    bool supportsArm64El1El2 = false;
    bool supportsVirtioBlk = false;
    bool supportsVirtioNet = false;
    bool supportsVirtioInput = false;
    bool supportsVirtioGpu2d = false;
    bool supportsVirtioGpu3dSigned = false;
    bool supportsUefiGop = false;
    bool supportsSecureBootVars = false;
    bool supportsAcpiTpm2Crb = false;
    std::string vmmStatus = "NOT_IMPLEMENTED"; // Strictly NOT_IMPLEMENTED until real VMM runner exists
    std::string architectureNote;
};

class IVmBackend {
public:
    virtual ~IVmBackend() = default;

    virtual BackendType Type() const = 0;
    virtual std::string Name() const = 0;
    virtual VmBackendInfo Probe(const HardwareInfo& hw) const = 0;

    virtual VmmCapabilityDescriptor DescribeCapabilities(const HardwareInfo&) const {
        VmmCapabilityDescriptor d;
        d.backendId = ToString(Type());
        d.vmmStatus = "NOT_IMPLEMENTED";
        d.architectureNote = "Backend interface registered; live VMM execution engine is NOT_IMPLEMENTED.";
        return d;
    }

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
ErrorInfo BuildNotImplementedStatus(const std::string& component);
std::string VmBackendInfoToJson(const VmBackendInfo& info);
std::string VmmCapabilityToJson(const VmmCapabilityDescriptor& desc);

} // namespace windroid
