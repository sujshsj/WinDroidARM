#pragma once

#include "windroid/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace windroid {

struct HardwareInfo {
    std::string manufacturer;
    std::string model;
    std::string socName;
    std::string hardware;
    std::string chipsetVendor;
    std::string cpuArchitecture; // e.g., arm64-v8a / x86_64
    bool isArm64 = false;
    int32_t cpuCoreCount = 0;
    std::vector<std::string> cpuFeatures;
    bool hasVirtExtensions = false; // e.g., EL2 / ARMv8.x indicators if exposed

    std::string androidVersion;
    int32_t apiLevel = 0;
    std::string kernelVersion;

    uint64_t totalRamBytes = 0;
    uint64_t availableRamBytes = 0;
    uint64_t totalStorageBytes = 0;
    uint64_t availableStorageBytes = 0;

    bool hasDevKvm = false;
    int32_t devKvmErrno = 0;
    bool hasDevGunyah = false;
    int32_t devGunyahErrno = 0;
    bool hasDevGzvm = false;
    int32_t devGzvmErrno = 0;

    std::string hypervisorProperty;
    bool hypervisorVmSupported = false;
    bool hypervisorProtectedVmSupported = false;
    bool avfApexPresent = false;
    bool avfManagePermission = false;
    bool avfCustomVmPermission = false;

    std::vector<std::string> limitations;
};

class HardwareDetector {
public:
    HardwareInfo Detect(const std::string& storagePath = "/data");

    // Pure parsing helpers used for both runtime detection and deterministic unit testing.
    static void ParseCpuInfo(const std::string& cpuInfoText, HardwareInfo& out);
    static void ParseMemInfo(const std::string& memInfoText, HardwareInfo& out);
    static std::string InferChipsetVendor(const std::string& socName, const std::string& hardware);
    static bool IsArm64Arch(const std::string& arch);

    // Enrich with values collected by Android Java APIs (Build, ActivityManager, PackageManager).
    static void ApplyAndroidHints(
        HardwareInfo& info,
        const std::string& manufacturer,
        const std::string& model,
        const std::string& socName,
        const std::string& board,
        const std::string& primaryAbi,
        const std::string& androidRelease,
        int32_t sdkInt,
        uint64_t totalRamBytes,
        uint64_t availRamBytes,
        uint64_t totalStorageBytes,
        uint64_t availStorageBytes,
        bool avfManagePerm,
        bool avfCustomPerm);

    static std::string ToJson(const HardwareInfo& info);
};

} // namespace windroid
