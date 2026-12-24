#include "windroid/vm_backends.hpp"

#include "windroid/json_util.hpp"

#include <cstring>
#include <sstream>

namespace windroid {

ErrorInfo ValidateVmConfig(const VmConfig& config, const HardwareInfo& hw) {
    if (!hw.isArm64) {
        return ErrorInfo::Make(
            ErrorCode::NOT_AVAILABLE,
            "Windows 11 ARM64 VM requires an ARM64 host CPU (detected: " + hw.cpuArchitecture + ")");
    }
    if (config.vcpuCount < 1 || config.vcpuCount > 8) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "vCPU count must be between 1 and 8");
    }
    if (config.memoryMb < 2048) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Windows 11 ARM64 requires at least 2048 MB guest RAM (4096+ MB recommended)");
    }
    const uint64_t totalRamMb = hw.totalRamBytes / (1024ULL * 1024ULL);
    if (totalRamMb > 0 && config.memoryMb > (totalRamMb * 3ULL) / 4ULL) {
        return ErrorInfo::Make(
            ErrorCode::OUT_OF_MEMORY,
            "Requested guest RAM exceeds 75% of host physical memory");
    }
    if (config.diskSizeGb < 20 || config.diskSizeGb > 256) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Virtual disk size must be between 20 GB and 256 GB");
    }
    if (!config.enableSecureBoot || !config.enableTpm2) {
        return ErrorInfo::Make(
            ErrorCode::SECURITY_POLICY_BLOCKED,
            "WinDroid ARM enforces Secure Boot and TPM 2.0 policy; bypassing Windows 11 requirements is disabled.");
    }
    if (config.enableExperimental3d) {
        return ErrorInfo::Make(
            ErrorCode::SECURITY_POLICY_BLOCKED,
            "Experimental guest 3D WDDM drivers require test-signing/Secure Boot off, which is disallowed by project policy.");
    }
    if (config.displayWidth < 640 || config.displayHeight < 480 || config.displayWidth > 3840 || config.displayHeight > 2160) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Display resolution out of supported range (640x480 to 3840x2160)");
    }
    return ErrorInfo::Success();
}

std::string VmBackendInfoToJson(const VmBackendInfo& info) {
    std::ostringstream oss;
    oss << "{"
        << "\"type\":" << json::Quote(ToString(info.type)) << ","
        << "\"name\":" << json::Quote(info.name) << ","
        << "\"availability\":" << json::Quote(ToString(info.availability)) << ","
        << "\"capabilityStatus\":" << json::Quote(ToString(info.capabilityStatus)) << ","
        << "\"supportsUefi\":" << (info.supportsUefi ? "true" : "false") << ","
        << "\"supportsSecureBoot\":" << (info.supportsSecureBoot ? "true" : "false") << ","
        << "\"supportsTpm2\":" << (info.supportsTpm2 ? "true" : "false") << ","
        << "\"supportsPauseResume\":" << (info.supportsPauseResume ? "true" : "false") << ","
        << "\"supportsDisplay2d\":" << (info.supportsDisplay2d ? "true" : "false") << ","
        << "\"supportsGuest3d\":" << (info.supportsGuest3d ? "true" : "false") << ","
        << "\"reason\":" << json::Quote(info.reason) << ","
        << "\"evidence\":" << json::Quote(info.evidence) << ","
        << "\"missingPrerequisites\":[";
    for (size_t i = 0; i < info.missingPrerequisites.size(); ++i) {
        if (i > 0) oss << ",";
        oss << json::Quote(info.missingPrerequisites[i]);
    }
    oss << "]}";
    return oss.str();
}

// --- AvfPkvmBackend ---
VmBackendInfo AvfPkvmBackend::Probe(const HardwareInfo& hw) const {
    VmBackendInfo info;
    info.type = Type();
    info.name = Name();
    info.supportsUefi = false;
    info.supportsSecureBoot = false;
    info.supportsTpm2 = false;
    info.supportsPauseResume = false;
    info.supportsDisplay2d = true;
    info.supportsGuest3d = false;
    info.evidence = "AOSP VirtualizationService (@SystemApi) / com.android.virt APEX probe";

    if (!hw.isArm64) {
        info.availability = BackendAvailability::NOT_AVAILABLE;
        info.capabilityStatus = CapabilityStatus::DETECTED;
        info.reason = "AVF is supported only on ARM64 Android devices.";
        return info;
    }
    if (!hw.avfApexPresent && !hw.hypervisorVmSupported) {
        info.availability = BackendAvailability::NOT_AVAILABLE;
        info.capabilityStatus = CapabilityStatus::DETECTED;
        info.reason = "com.android.virt APEX and ro.boot.hypervisor.vm.supported were not detected.";
        info.missingPrerequisites.push_back("Android 13+ device with AVF enabled in OEM firmware");
        return info;
    }
    if (!hw.avfManagePermission || !hw.avfCustomVmPermission) {
        info.availability = BackendAvailability::HARDWARE_ONLY_NO_PERMISSION;
        info.capabilityStatus = CapabilityStatus::HARDWARE_CAPABLE;
        info.reason = "AVF infrastructure detected, but app lacks @SystemApi permissions (MANAGE_VIRTUAL_MACHINE / USE_CUSTOM_VIRTUAL_MACHINE).";
        if (!hw.avfManagePermission) info.missingPrerequisites.push_back("android.permission.MANAGE_VIRTUAL_MACHINE");
        if (!hw.avfCustomVmPermission) info.missingPrerequisites.push_back("android.permission.USE_CUSTOM_VIRTUAL_MACHINE");
        info.missingPrerequisites.push_back("Legitimate ARM64 UEFI firmware with Secure Boot & TPM 2.0 guest profile");
        return info;
    }

    // Even when permissions exist on dev builds, stock AVF lacks production Windows Secure Boot UEFI + TPM 2.0.
    info.availability = BackendAvailability::MISSING_PREREQUISITES;
    info.capabilityStatus = CapabilityStatus::HARDWARE_CAPABLE;
    info.reason = "AVF permissions present, but stock AVF does not provide a production Secure Boot ARM64 UEFI + TPM 2.0 device profile for Windows 11.";
    info.missingPrerequisites.push_back("Signed ARM64 UEFI firmware payload compatible with AVF custom VM config");
    info.missingPrerequisites.push_back("Compliant TPM 2.0 / vTPM device backend for Windows 11 NT kernel");
    return info;
}

ErrorInfo AvfPkvmBackend::Configure(const VmConfig& config) {
    config_ = config;
    state_ = VmState::UNAVAILABLE;
    lastError_ = "AVF native Windows 11 UEFI/TPM 2.0 boot path is not implemented for stock Android APKs.";
    return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, lastError_);
}

ErrorInfo AvfPkvmBackend::Start() {
    lastError_ = "AVF backend cannot launch Windows 11 ARM64 without VirtualMachineManager @SystemApi access, UEFI Secure Boot, and TPM 2.0.";
    return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, lastError_);
}
ErrorInfo AvfPkvmBackend::Pause() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Pause not supported without active AVF VM"); }
ErrorInfo AvfPkvmBackend::Resume() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Resume not supported without active AVF VM"); }
ErrorInfo AvfPkvmBackend::Shutdown() {
    state_ = VmState::STOPPED;
    return ErrorInfo::Success();
}
ErrorInfo AvfPkvmBackend::SendInput(const InputEvent&) {
    return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, "No active AVF VM session");
}

// --- GunyahBackend ---
VmBackendInfo GunyahBackend::Probe(const HardwareInfo& hw) const {
    VmBackendInfo info;
    info.type = Type();
    info.name = Name();
    info.evidence = "Probed /dev/gunyah access(R_OK|W_OK) errno=" + std::to_string(hw.devGunyahErrno);

    if (!hw.hasDevGunyah) {
        info.availability = BackendAvailability::NOT_AVAILABLE;
        info.capabilityStatus = CapabilityStatus::UNKNOWN;
        info.reason = "/dev/gunyah not present on this device.";
        return info;
    }
    if (hw.devGunyahErrno != 0) {
        info.availability = BackendAvailability::HARDWARE_ONLY_NO_PERMISSION;
        info.capabilityStatus = CapabilityStatus::HARDWARE_CAPABLE;
        info.reason = "/dev/gunyah exists, but SELinux/UID restricts direct access from normal APKs (" + std::string(std::strerror(hw.devGunyahErrno)) + ").";
        info.missingPrerequisites.push_back("System VMM access via AVF (direct access blocked without weakening SELinux)");
        return info;
    }
    info.availability = BackendAvailability::NOT_IMPLEMENTED;
    info.capabilityStatus = CapabilityStatus::BACKEND_ACCESSIBLE;
    info.reason = "/dev/gunyah is accessible, but a direct Gunyah VMM + UEFI/TPM 2.0 runner is not implemented in this build.";
    info.missingPrerequisites.push_back("Open-source Gunyah VMM integration (crosvm/gunyah)");
    return info;
}

ErrorInfo GunyahBackend::Configure(const VmConfig&) {
    lastError_ = "Direct Qualcomm Gunyah backend is NOT IMPLEMENTED for non-root APKs.";
    return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, lastError_);
}
ErrorInfo GunyahBackend::Start() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Qualcomm Gunyah backend NOT IMPLEMENTED"); }
ErrorInfo GunyahBackend::Pause() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Qualcomm Gunyah backend NOT IMPLEMENTED"); }
ErrorInfo GunyahBackend::Resume() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Qualcomm Gunyah backend NOT IMPLEMENTED"); }
ErrorInfo GunyahBackend::Shutdown() { state_ = VmState::STOPPED; return ErrorInfo::Success(); }
ErrorInfo GunyahBackend::SendInput(const InputEvent&) { return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, "Gunyah VM not running"); }

// --- GenieZoneBackend ---
VmBackendInfo GenieZoneBackend::Probe(const HardwareInfo& hw) const {
    VmBackendInfo info;
    info.type = Type();
    info.name = Name();
    info.evidence = "Probed /dev/gzvm access(R_OK|W_OK) errno=" + std::to_string(hw.devGzvmErrno);

    if (!hw.hasDevGzvm) {
        info.availability = BackendAvailability::NOT_AVAILABLE;
        info.capabilityStatus = CapabilityStatus::UNKNOWN;
        info.reason = "/dev/gzvm not present on this device.";
        return info;
    }
    if (hw.devGzvmErrno != 0) {
        info.availability = BackendAvailability::HARDWARE_ONLY_NO_PERMISSION;
        info.capabilityStatus = CapabilityStatus::HARDWARE_CAPABLE;
        info.reason = "/dev/gzvm exists, but SELinux/UID restricts direct access from normal APKs (" + std::string(std::strerror(hw.devGzvmErrno)) + ").";
        info.missingPrerequisites.push_back("System VMM access via AVF (direct access blocked without weakening SELinux)");
        return info;
    }
    info.availability = BackendAvailability::NOT_IMPLEMENTED;
    info.capabilityStatus = CapabilityStatus::BACKEND_ACCESSIBLE;
    info.reason = "/dev/gzvm is accessible, but direct GenieZone VMM + UEFI/TPM 2.0 integration is not implemented.";
    return info;
}

ErrorInfo GenieZoneBackend::Configure(const VmConfig&) {
    lastError_ = "Direct MediaTek GenieZone backend is NOT IMPLEMENTED for non-root APKs.";
    return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, lastError_);
}
ErrorInfo GenieZoneBackend::Start() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "MediaTek GenieZone backend NOT IMPLEMENTED"); }
ErrorInfo GenieZoneBackend::Pause() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "MediaTek GenieZone backend NOT IMPLEMENTED"); }
ErrorInfo GenieZoneBackend::Resume() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "MediaTek GenieZone backend NOT IMPLEMENTED"); }
ErrorInfo GenieZoneBackend::Shutdown() { state_ = VmState::STOPPED; return ErrorInfo::Success(); }
ErrorInfo GenieZoneBackend::SendInput(const InputEvent&) { return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, "GenieZone VM not running"); }

// --- DirectKvmBackend ---
VmBackendInfo DirectKvmBackend::Probe(const HardwareInfo& hw) const {
    VmBackendInfo info;
    info.type = Type();
    info.name = Name();
    info.evidence = "Probed /dev/kvm access(R_OK|W_OK) errno=" + std::to_string(hw.devKvmErrno);

    if (!hw.hasDevKvm) {
        info.availability = BackendAvailability::NOT_AVAILABLE;
        info.capabilityStatus = CapabilityStatus::UNKNOWN;
        info.reason = "/dev/kvm not present on this host.";
        return info;
    }
    if (!hw.isArm64) {
        info.availability = BackendAvailability::NOT_AVAILABLE;
        info.capabilityStatus = CapabilityStatus::DETECTED;
        info.reason = "/dev/kvm present on non-ARM64 host (" + hw.cpuArchitecture + "); cannot natively virtualize ARM64 Windows 11.";
        return info;
    }
    if (hw.devKvmErrno != 0) {
        info.availability = BackendAvailability::HARDWARE_ONLY_NO_PERMISSION;
        info.capabilityStatus = CapabilityStatus::HARDWARE_CAPABLE;
        info.reason = "/dev/kvm exists, but normal APK lacks R/W permission (" + std::string(std::strerror(hw.devKvmErrno)) + ").";
        return info;
    }
    info.availability = BackendAvailability::NOT_IMPLEMENTED;
    info.capabilityStatus = CapabilityStatus::BACKEND_ACCESSIBLE;
    info.reason = "/dev/kvm is accessible, but KVM VMM execution engine (ARM64 GICv3/UEFI/TPM 2.0) is not bundled in this APK.";
    info.missingPrerequisites.push_back("Embedded open-source ARM64 VMM payload with Secure Boot UEFI and TPM 2.0");
    return info;
}

ErrorInfo DirectKvmBackend::Configure(const VmConfig&) {
    lastError_ = "Direct KVM VMM runner is NOT IMPLEMENTED.";
    return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, lastError_);
}
ErrorInfo DirectKvmBackend::Start() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Direct KVM backend NOT IMPLEMENTED"); }
ErrorInfo DirectKvmBackend::Pause() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Direct KVM backend NOT IMPLEMENTED"); }
ErrorInfo DirectKvmBackend::Resume() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Direct KVM backend NOT IMPLEMENTED"); }
ErrorInfo DirectKvmBackend::Shutdown() { state_ = VmState::STOPPED; return ErrorInfo::Success(); }
ErrorInfo DirectKvmBackend::SendInput(const InputEvent&) { return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, "Direct KVM VM not running"); }

// --- UserspaceArm64Backend ---
VmBackendInfo UserspaceArm64Backend::Probe(const HardwareInfo&) const {
    VmBackendInfo info;
    info.type = Type();
    info.name = Name();
    info.availability = BackendAvailability::NOT_IMPLEMENTED;
    info.capabilityStatus = CapabilityStatus::UNKNOWN;
    info.reason = "No audited userspace VMM binary or licensed ARM64 UEFI/vTPM payload is bundled (pure emulation is excluded from faking readiness).";
    info.evidence = "WinDroid ARM avoids bundling untrusted prebuilt binaries or unlicensed firmware.";
    info.missingPrerequisites.push_back("Audited open-source native hypervisor/VMM (e.g., Android AVF / crosvm Rust VMM — no QEMU)");
    info.missingPrerequisites.push_back("Legitimate ARM64 UEFI firmware + TPM 2.0 implementation");
    return info;
}

ErrorInfo UserspaceArm64Backend::Configure(const VmConfig&) {
    lastError_ = "Userspace ARM64 backend is NOT IMPLEMENTED.";
    return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, lastError_);
}
ErrorInfo UserspaceArm64Backend::Start() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Userspace ARM64 backend NOT IMPLEMENTED"); }
ErrorInfo UserspaceArm64Backend::Pause() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Userspace ARM64 backend NOT IMPLEMENTED"); }
ErrorInfo UserspaceArm64Backend::Resume() { return ErrorInfo::Make(ErrorCode::NOT_IMPLEMENTED, "Userspace ARM64 backend NOT IMPLEMENTED"); }
ErrorInfo UserspaceArm64Backend::Shutdown() { state_ = VmState::STOPPED; return ErrorInfo::Success(); }
ErrorInfo UserspaceArm64Backend::SendInput(const InputEvent&) { return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, "Userspace VM not running"); }

// --- BackendRegistry ---
BackendRegistry::BackendRegistry() {
    backends_.push_back(std::make_unique<AvfPkvmBackend>());
    backends_.push_back(std::make_unique<GunyahBackend>());
    backends_.push_back(std::make_unique<GenieZoneBackend>());
    backends_.push_back(std::make_unique<DirectKvmBackend>());
    backends_.push_back(std::make_unique<UserspaceArm64Backend>());
}

std::vector<VmBackendInfo> BackendRegistry::ProbeAll(const HardwareInfo& hw) const {
    std::vector<VmBackendInfo> out;
    out.reserve(backends_.size());
    for (const auto& b : backends_) {
        out.push_back(b->Probe(hw));
    }
    return out;
}

IVmBackend* BackendRegistry::FindBackend(BackendType type) {
    for (const auto& b : backends_) {
        if (b->Type() == type) return b.get();
    }
    return nullptr;
}

IVmBackend* BackendRegistry::SelectBestBackend(const HardwareInfo& hw, BackendType preferred) {
    if (preferred != BackendType::NONE) {
        IVmBackend* b = FindBackend(preferred);
        if (b && b->Probe(hw).availability == BackendAvailability::AVAILABLE) {
            return b;
        }
    }
    for (const auto& b : backends_) {
        if (b->Probe(hw).availability == BackendAvailability::AVAILABLE) {
            return b.get();
        }
    }
    return nullptr;
}

void BackendRegistry::RegisterBackend(std::unique_ptr<IVmBackend> backend) {
    if (!backend) return;
    backends_.push_back(std::move(backend));
}

std::string BackendRegistry::ProbeAllToJson(const HardwareInfo& hw) const {
    auto list = ProbeAll(hw);
    std::ostringstream oss;
    oss << "[";
    for (size_t i = 0; i < list.size(); ++i) {
        if (i > 0) oss << ",";
        oss << VmBackendInfoToJson(list[i]);
    }
    oss << "]";
    return oss.str();
}

std::string BackendRegistry::DescribeAllCapabilitiesToJson(const HardwareInfo& hw) const {
    std::ostringstream oss;
    oss << "[";
    for (size_t i = 0; i < backends_.size(); ++i) {
        if (i > 0) oss << ",";
        oss << VmmCapabilityToJson(backends_[i]->DescribeCapabilities(hw));
    }
    oss << "]";
    return oss.str();
}

ErrorInfo BuildNotImplementedStatus(const std::string& component) {
    return ErrorInfo::Make(
        ErrorCode::NOT_IMPLEMENTED,
        component + " is NOT_IMPLEMENTED in this build (requires a supported ARM64 hypervisor backend with legitimate UEFI Secure Boot and TPM 2.0).");
}

std::string VmmCapabilityToJson(const VmmCapabilityDescriptor& d) {
    std::ostringstream oss;
    oss << "{"
        << "\"backendId\":" << json::Quote(d.backendId) << ","
        << "\"supportsArm64El1El2\":" << (d.supportsArm64El1El2 ? "true" : "false") << ","
        << "\"supportsVirtioBlk\":" << (d.supportsVirtioBlk ? "true" : "false") << ","
        << "\"supportsVirtioNet\":" << (d.supportsVirtioNet ? "true" : "false") << ","
        << "\"supportsVirtioInput\":" << (d.supportsVirtioInput ? "true" : "false") << ","
        << "\"supportsVirtioGpu2d\":" << (d.supportsVirtioGpu2d ? "true" : "false") << ","
        << "\"supportsVirtioGpu3dSigned\":" << (d.supportsVirtioGpu3dSigned ? "true" : "false") << ","
        << "\"supportsUefiGop\":" << (d.supportsUefiGop ? "true" : "false") << ","
        << "\"supportsSecureBootVars\":" << (d.supportsSecureBootVars ? "true" : "false") << ","
        << "\"supportsAcpiTpm2Crb\":" << (d.supportsAcpiTpm2Crb ? "true" : "false") << ","
        << "\"vmmStatus\":" << json::Quote(d.vmmStatus) << ","
        << "\"architectureNote\":" << json::Quote(d.architectureNote)
        << "}";
    return oss.str();
}

} // namespace windroid
