#pragma once

#include "windroid/hardware_detector.hpp"
#include "windroid/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace windroid {

struct GpuInfo {
    bool vulkanLibraryLoaded = false;
    bool vulkanSupported = false;
    uint32_t instanceApiVersion = 0;
    uint32_t deviceApiVersion = 0;
    uint32_t driverVersion = 0;
    uint32_t vendorId = 0;
    uint32_t deviceId = 0;
    std::string deviceName;
    std::string vendorName;
    std::string deviceType;
    uint32_t maxImageDimension2D = 0;
    bool hasGraphicsQueue = false;
    bool hasSwapchainExtension = false;
    bool hasAndroidSurfaceExtension = false;
    bool hasAhbExternalMemory = false;
    bool hasExternalMemoryFd = false;
    std::vector<std::string> extensions;
    std::string errorDetail;
};

struct DeviceProfile {
    std::string id;
    std::string family;        // e.g., Qualcomm Snapdragon, MediaTek Dimensity, Samsung Exynos, Google Tensor
    std::string socPattern;    // Case-insensitive substring matcher
    std::string gpuFamily;     // Adreno, Mali, Xclipse, Immortalis
    std::string expectedHypervisor;
    CapabilityStatus documentedStatus = CapabilityStatus::UNKNOWN;
    bool windowsBootVerified = false;
    bool gpuAccelVerified = false;
    std::string evidence;
    std::string notes;
};

struct CompatibilityReport {
    CapabilityStatus hostHardwareStatus = CapabilityStatus::UNKNOWN;
    CapabilityStatus hostGraphicsStatus = CapabilityStatus::UNKNOWN;
    CapabilityStatus virtualizationStatus = CapabilityStatus::UNKNOWN;
    CapabilityStatus windowsBootStatus = CapabilityStatus::UNKNOWN;
    CapabilityStatus guestGpuAccelStatus = CapabilityStatus::UNKNOWN;

    BackendType recommendedBackend = BackendType::NONE;
    std::string matchedProfileId;
    std::string matchedFamily;
    std::string summary;
    std::vector<std::string> blockers;
    std::vector<std::string> recommendations;
    std::vector<std::string> evidence;

    bool meetsMinimumArm64 = false;
    bool meetsMinimumRam = false;      // >= 6 GB total for realistic Windows 11 ARM64 VM
    bool meetsRecommendedRam = false;  // >= 8 GB total
    bool meetsMinimumStorage = false;  // >= 24 GB free (ISO + virtual disk + overhead)
    bool meetsHostVulkan = false;
};

class CompatibilityDatabase {
public:
    CompatibilityDatabase();

    const std::vector<DeviceProfile>& Profiles() const { return profiles_; }

    // Evaluates any ARM64 device dynamically (even without a matching hardcoded profile).
    CompatibilityReport Evaluate(
        const HardwareInfo& hw,
        const GpuInfo& gpu,
        BackendAvailability avfAvail,
        BackendAvailability gunyahAvail,
        BackendAvailability gzvmAvail,
        BackendAvailability kvmAvail,
        BackendAvailability userspaceAvail) const;

    static std::string ToJson(const CompatibilityReport& report);
    std::string ProfilesToJson() const;

private:
    std::vector<DeviceProfile> profiles_;
};

} // namespace windroid
