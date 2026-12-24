#include "test_framework.hpp"
#include "windroid/compatibility_db.hpp"
#include "windroid/hardware_detector.hpp"

int main() {
    using namespace windroid;

    // Parse realistic ARM64 /proc/cpuinfo
    HardwareInfo parsed;
    parsed.isArm64 = true;
    const char* armCpuInfo =
        "processor\t: 0\n"
        "Features\t: fp asimd evtstrm aes pmull sha1 sha2 crc32 atomics\n"
        "processor\t: 1\n"
        "Features\t: fp asimd evtstrm aes pmull sha1 sha2 crc32 atomics\n"
        "Hardware\t: Qualcomm Technologies, Inc SM8650\n";
    HardwareDetector::ParseCpuInfo(armCpuInfo, parsed);
    W_CHECK(parsed.cpuCoreCount == 2);
    W_CHECK(parsed.hardware.find("SM8650") != std::string::npos);
    W_CHECK(!parsed.cpuFeatures.empty());
    W_CHECK(HardwareDetector::InferChipsetVendor("SM8650", parsed.hardware) == "Qualcomm");
    W_CHECK(HardwareDetector::InferChipsetVendor("SM6375", "") == "Qualcomm");
    W_CHECK(HardwareDetector::InferChipsetVendor("MT6989", "") == "MediaTek");
    W_CHECK(HardwareDetector::InferChipsetVendor("Google Tensor G4", "") == "Google");
    W_CHECK(HardwareDetector::InferChipsetVendor("Exynos 2400", "") == "Samsung");
    W_CHECK(HardwareDetector::IsArm64Arch("aarch64"));
    W_CHECK(HardwareDetector::IsArm64Arch("arm64-v8a"));
    W_CHECK(!HardwareDetector::IsArm64Arch("x86_64"));

    // Parse /proc/meminfo
    const char* memText =
        "MemTotal:       12288000 kB\n"
        "MemFree:         2048000 kB\n"
        "MemAvailable:    7168000 kB\n";
    HardwareDetector::ParseMemInfo(memText, parsed);
    W_CHECK(parsed.totalRamBytes == 12288000ULL * 1024ULL);
    W_CHECK(parsed.availableRamBytes == 7168000ULL * 1024ULL);

    // CompatibilityDatabase never overclaims Windows boot or 3D acceleration
    CompatibilityDatabase db;
    W_CHECK(db.Profiles().size() >= 18);
    for (const auto& p : db.Profiles()) {
        W_CHECK(!p.windowsBootVerified);
        W_CHECK(!p.gpuAccelVerified);
        W_CHECK(p.documentedStatus != CapabilityStatus::WINDOWS_BOOT_TESTED);
        W_CHECK(p.documentedStatus != CapabilityStatus::GPU_ACCELERATION_TESTED);
    }

    HardwareInfo hw;
    hw.isArm64 = true;
    hw.cpuArchitecture = "arm64-v8a";
    hw.socName = "SM8650";
    hw.cpuCoreCount = 8;
    hw.totalRamBytes = 12ULL * 1024ULL * 1024ULL * 1024ULL;
    hw.availableStorageBytes = 40ULL * 1024ULL * 1024ULL * 1024ULL;

    GpuInfo gpu;
    gpu.vulkanLibraryLoaded = true;
    gpu.vulkanSupported = true;
    gpu.hasGraphicsQueue = true;
    gpu.hasSwapchainExtension = true;
    gpu.hasAndroidSurfaceExtension = true;

    auto rep = db.Evaluate(
        hw, gpu,
        BackendAvailability::HARDWARE_ONLY_NO_PERMISSION,
        BackendAvailability::HARDWARE_ONLY_NO_PERMISSION,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_IMPLEMENTED);
    W_CHECK(rep.matchedProfileId == "qualcomm-snapdragon-8gen3-avf");
    W_CHECK(rep.hostGraphicsStatus == CapabilityStatus::BACKEND_ACCESSIBLE);
    W_CHECK(rep.virtualizationStatus == CapabilityStatus::HARDWARE_CAPABLE);
    W_CHECK(rep.windowsBootStatus == CapabilityStatus::UNKNOWN);
    W_CHECK(rep.guestGpuAccelStatus == CapabilityStatus::UNKNOWN);
    W_CHECK(rep.recommendedBackend == BackendType::NONE);

    // Additional device profile matching checks
    HardwareInfo mt9400 = hw; mt9400.socName = "MT6991"; mt9400.hardware = "MediaTek";
    W_CHECK(db.Evaluate(mt9400, gpu, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_IMPLEMENTED).matchedProfileId == "mediatek-dimensity-9400-mt6991");

    HardwareInfo ex2400 = hw; ex2400.socName = "s5e9945"; ex2400.hardware = "Samsung";
    W_CHECK(db.Evaluate(ex2400, gpu, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_IMPLEMENTED).matchedProfileId == "samsung-exynos-2400-s5e9945");

    HardwareInfo pixel9 = hw; pixel9.socName = "Tensor G4"; pixel9.model = "Pixel 9";
    W_CHECK(db.Evaluate(pixel9, gpu, BackendAvailability::HARDWARE_ONLY_NO_PERMISSION, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_AVAILABLE, BackendAvailability::NOT_IMPLEMENTED).matchedProfileId == "google-tensor-pixel-9-pkvm");

    // Dynamic evaluation for unknown new ARM64 SoC without hardcoded entry
    HardwareInfo customHw = hw;
    customHw.socName = "FutureSoC-9999";
    customHw.hardware = "CustomBoard";
    auto dyn = db.Evaluate(
        customHw, gpu,
        BackendAvailability::AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_IMPLEMENTED);
    W_CHECK(dyn.matchedProfileId == "dynamic-generic-arm64");
    W_CHECK(dyn.recommendedBackend == BackendType::AVF_PKVM);
    W_CHECK(dyn.virtualizationStatus == CapabilityStatus::BACKEND_ACCESSIBLE);
    W_CHECK(dyn.windowsBootStatus == CapabilityStatus::UNKNOWN);

    // Non-ARM64 host rejected cleanly
    HardwareInfo x86Hw = hw;
    x86Hw.isArm64 = false;
    x86Hw.cpuArchitecture = "x86_64";
    auto x86Rep = db.Evaluate(
        x86Hw, gpu,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_IMPLEMENTED);
    W_CHECK(!x86Rep.meetsMinimumArm64);
    W_CHECK(!x86Rep.blockers.empty());

    // Real-device SM6375 profile check (verified Xiaomi 25057RN09I, Android 16, v0.3.0-m2)
    HardwareInfo sm6375 = hw;
    sm6375.socName = "SM6375";
    sm6375.hardware = "Qualcomm";
    auto smRep = db.Evaluate(
        sm6375, gpu,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_AVAILABLE,
        BackendAvailability::NOT_IMPLEMENTED);
    W_CHECK(smRep.matchedProfileId == "qualcomm-snapdragon-695-sm6375");
    W_CHECK(smRep.windowsBootStatus == CapabilityStatus::UNKNOWN);
    W_CHECK(smRep.guestGpuAccelStatus == CapabilityStatus::UNKNOWN);

    return wtest::Summary("test_scanner_compat");
}
