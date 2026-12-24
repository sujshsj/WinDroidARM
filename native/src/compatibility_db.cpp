#include "windroid/compatibility_db.hpp"

#include "windroid/json_util.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace windroid {
namespace {

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

constexpr uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;

} // namespace

CompatibilityDatabase::CompatibilityDatabase()
    : profiles_{
        // Profiles represent documented chipset families only — never falsely claiming Windows boot verification.
        {
            "qualcomm-snapdragon-8gen-avf",
            "Qualcomm Snapdragon",
            "sm8650",
            "Adreno 750",
            "Qualcomm Gunyah / AVF",
            CapabilityStatus::DETECTED,
            false,
            false,
            "Qualcomm Gunyah hypervisor architecture documented for AVF pVMs (2024).",
            "Direct /dev/gunyah is restricted by SELinux on retail Android; AVF permissions + UEFI/TPM 2.0 are required for Windows 11."
        },
        {
            "qualcomm-snapdragon-elite-sm8750",
            "Qualcomm Snapdragon",
            "sm8750",
            "Adreno 830",
            "Qualcomm Gunyah / AVF",
            CapabilityStatus::DETECTED,
            false,
            false,
            "Snapdragon 8 Elite family; Gunyah/AVF support varies by OEM firmware.",
            "Runtime check determines actual AVF exposure; Windows 11 ARM64 boot is untested in this build."
        },
        {
            "qualcomm-snapdragon-695-sm6375",
            "Qualcomm Snapdragon 695 / 6s Gen 3",
            "sm6375",
            "Adreno (TM) 619",
            "Qualcomm Gunyah / AVF (OEM dependent)",
            CapabilityStatus::DETECTED,
            false,
            false,
            "Real device user log (Dec 2026): aarch64, SM6375, 8 cores, Adreno (TM) 619, Vulkan API 1.3.128 detected.",
            "Export full diagnostic log to inspect RAM, storage, /dev/gunyah errno, and AVF permissions before assuming VM eligibility."
        },
        {
            "qualcomm-snapdragon-generic",
            "Qualcomm Snapdragon",
            "snapdragon",
            "Adreno",
            "Qualcomm Gunyah / AVF",
            CapabilityStatus::DETECTED,
            false,
            false,
            "Generic Snapdragon family profile.",
            "Do not assume hypervisor access from chipset name alone; inspect runtime probes."
        },
        {
            "mediatek-dimensity-9300-9400",
            "MediaTek Dimensity",
            "mt6989",
            "Immortalis-G720",
            "MediaTek GenieZone / AVF",
            CapabilityStatus::DETECTED,
            false,
            false,
            "crosvm GenieZone backend exists upstream in AOSP; OEM firmware enablement varies.",
            "Direct /dev/gzvm is blocked for untrusted_app APKs on stock builds."
        },
        {
            "mediatek-dimensity-generic",
            "MediaTek Dimensity",
            "dimensity",
            "Mali / Immortalis",
            "MediaTek GenieZone / AVF",
            CapabilityStatus::DETECTED,
            false,
            false,
            "Generic MediaTek Dimensity profile.",
            "Runtime permission and firmware probes govern capability status."
        },
        {
            "google-tensor-g3-g4-pkvm",
            "Google Tensor",
            "tensor",
            "Mali / Immortalis",
            "pKVM / AVF",
            CapabilityStatus::DETECTED,
            false,
            false,
            "Google Pixel Tensor devices ship pKVM + AVF (Android 13-16 CDD §9.17).",
            "MANAGE_VIRTUAL_MACHINE and custom UEFI+TPM 2.0 guest stack remain prerequisites for Windows 11."
        },
        {
            "samsung-exynos-xclipse",
            "Samsung Exynos",
            "exynos",
            "Xclipse",
            "AVF / pKVM (OEM dependent)",
            CapabilityStatus::DETECTED,
            false,
            false,
            "Exynos/Xclipse ARM64 profile; AVF support depends on One UI kernel/APEX build.",
            "No verified retail APK Windows 11 ARM64 boot evidence."
        },
    } {}

CompatibilityReport CompatibilityDatabase::Evaluate(
    const HardwareInfo& hw,
    const GpuInfo& gpu,
    BackendAvailability avfAvail,
    BackendAvailability gunyahAvail,
    BackendAvailability gzvmAvail,
    BackendAvailability kvmAvail,
    BackendAvailability userspaceAvail) const {
    CompatibilityReport report;

    report.meetsMinimumArm64 = hw.isArm64;
    report.meetsMinimumRam = hw.totalRamBytes >= (6ULL * kGiB);
    report.meetsRecommendedRam = hw.totalRamBytes >= (8ULL * kGiB);
    report.meetsMinimumStorage = hw.availableStorageBytes >= (24ULL * kGiB);
    report.meetsHostVulkan = gpu.vulkanSupported && gpu.hasGraphicsQueue && gpu.hasSwapchainExtension;

    // Match profile dynamically without locking out unknown ARM64 SoCs.
    const std::string haystack = ToLower(hw.socName + " " + hw.hardware + " " + hw.chipsetVendor + " " + hw.model);
    const DeviceProfile* matched = nullptr;
    for (const auto& profile : profiles_) {
        if (haystack.find(ToLower(profile.socPattern)) != std::string::npos) {
            matched = &profile;
            break;
        }
    }
    if (matched) {
        report.matchedProfileId = matched->id;
        report.matchedFamily = matched->family;
        report.evidence.push_back(matched->evidence);
        report.recommendations.push_back(matched->notes);
    } else if (hw.isArm64) {
        report.matchedProfileId = "dynamic-generic-arm64";
        report.matchedFamily = hw.chipsetVendor != "Unknown" ? (hw.chipsetVendor + " ARM64 (dynamic)") : "Generic ARM64 (dynamic)";
        report.evidence.push_back("Evaluated dynamically via runtime hardware and backend probes (no hardcoded model entry required).");
    } else {
        report.matchedProfileId = "non-arm64-host";
        report.matchedFamily = "Non-ARM64 Host";
    }

    // Host hardware status
    if (hw.isArm64) {
        report.hostHardwareStatus = (hw.totalRamBytes > 0 && hw.cpuCoreCount > 0)
            ? CapabilityStatus::HARDWARE_CAPABLE
            : CapabilityStatus::DETECTED;
    } else {
        report.hostHardwareStatus = CapabilityStatus::DETECTED;
        report.blockers.push_back("Host CPU is not ARM64 (" + hw.cpuArchitecture + "); native ARM64 virtualization requires an ARM64 Android host.");
    }

    if (!report.meetsMinimumRam) {
        report.blockers.push_back("Total RAM is below 6 GiB minimum recommended for genuine Windows 11 ARM64 VM.");
    } else if (!report.meetsRecommendedRam) {
        report.recommendations.push_back("8 GiB+ total RAM is recommended so Android host and Windows 11 guest remain stable.");
    }

    if (!report.meetsMinimumStorage) {
        report.blockers.push_back("Free storage is below 24 GiB (needed for official ISO + virtual disk image + overhead).");
    }

    // Host graphics status (strictly separated from guest GPU 3D acceleration)
    if (report.meetsHostVulkan) {
        report.hostGraphicsStatus = gpu.hasAndroidSurfaceExtension
            ? CapabilityStatus::BACKEND_ACCESSIBLE
            : CapabilityStatus::HARDWARE_CAPABLE;
    } else if (gpu.vulkanLibraryLoaded) {
        report.hostGraphicsStatus = CapabilityStatus::DETECTED;
        report.blockers.push_back("Vulkan library loaded, but swapchain/graphics queue requirements for M0 rendering are missing.");
    } else {
        report.hostGraphicsStatus = CapabilityStatus::UNKNOWN;
        report.blockers.push_back("Vulkan loader (libvulkan.so) could not be opened on this host.");
    }

    // Virtualization backend selection based strictly on runtime availability.
    struct Candidate {
        BackendType type;
        BackendAvailability avail;
    };
    const Candidate order[] = {
        {BackendType::AVF_PKVM, avfAvail},
        {BackendType::DIRECT_KVM, kvmAvail},
        {BackendType::QUALCOMM_GUNYAH, gunyahAvail},
        {BackendType::MEDIATEK_GENIEZONE, gzvmAvail},
        {BackendType::USERSPACE_ARM64, userspaceAvail},
    };

    bool anyHardwareOnly = false;
    bool anyMissingPrereq = false;
    for (const auto& c : order) {
        if (c.avail == BackendAvailability::AVAILABLE) {
            report.recommendedBackend = c.type;
            report.virtualizationStatus = CapabilityStatus::BACKEND_ACCESSIBLE;
            break;
        }
        if (c.avail == BackendAvailability::HARDWARE_ONLY_NO_PERMISSION) anyHardwareOnly = true;
        if (c.avail == BackendAvailability::MISSING_PREREQUISITES) anyMissingPrereq = true;
    }

    if (report.virtualizationStatus != CapabilityStatus::BACKEND_ACCESSIBLE) {
        if (anyHardwareOnly) {
            report.virtualizationStatus = CapabilityStatus::HARDWARE_CAPABLE;
            report.blockers.push_back("Hypervisor interface detected, but runtime permissions/SELinux restrict normal APK access.");
        } else if (anyMissingPrereq) {
            report.virtualizationStatus = CapabilityStatus::DETECTED;
            report.blockers.push_back("Virtualization backend prerequisites (permissions, UEFI firmware, or TPM 2.0) are incomplete.");
        } else {
            report.virtualizationStatus = hw.hypervisorVmSupported ? CapabilityStatus::HARDWARE_CAPABLE : CapabilityStatus::UNKNOWN;
            report.blockers.push_back("No accessible ARM64 virtualization backend is currently available to this APK.");
        }
    }

    // Never falsely claim Windows boot or guest 3D acceleration without actual verification evidence.
    report.windowsBootStatus = CapabilityStatus::UNKNOWN;
    report.guestGpuAccelStatus = CapabilityStatus::UNKNOWN;
    report.recommendations.push_back("Guest 3D acceleration (viogpu3d/Venus/Neptune) requires a Microsoft-signed WDDM ARM64 driver; prioritize 2D UEFI GOP/virtio-gpu first.");

    if (report.virtualizationStatus == CapabilityStatus::BACKEND_ACCESSIBLE &&
        report.meetsMinimumArm64 && report.meetsMinimumRam && report.meetsMinimumStorage) {
        report.summary = "Device meets baseline requirements for backend access; Windows 11 UEFI/TPM 2.0 boot testing is still required.";
    } else if (hw.isArm64 && report.meetsHostVulkan) {
        report.summary = "ARM64 host with Vulkan M0 capability detected, but virtualization/Windows 11 prerequisites block VM launch.";
    } else {
        report.summary = "Host cannot currently run a genuine Windows 11 ARM64 VM; review blockers below.";
    }
    return report;
}

std::string CompatibilityDatabase::ToJson(const CompatibilityReport& report) {
    auto writeArr = [](std::ostringstream& oss, const std::vector<std::string>& items) {
        oss << "[";
        for (size_t i = 0; i < items.size(); ++i) {
            if (i > 0) oss << ",";
            oss << json::Quote(items[i]);
        }
        oss << "]";
    };
    std::ostringstream oss;
    oss << "{"
        << "\"hostHardwareStatus\":" << json::Quote(ToString(report.hostHardwareStatus)) << ","
        << "\"hostGraphicsStatus\":" << json::Quote(ToString(report.hostGraphicsStatus)) << ","
        << "\"virtualizationStatus\":" << json::Quote(ToString(report.virtualizationStatus)) << ","
        << "\"windowsBootStatus\":" << json::Quote(ToString(report.windowsBootStatus)) << ","
        << "\"guestGpuAccelStatus\":" << json::Quote(ToString(report.guestGpuAccelStatus)) << ","
        << "\"recommendedBackend\":" << json::Quote(ToString(report.recommendedBackend)) << ","
        << "\"matchedProfileId\":" << json::Quote(report.matchedProfileId) << ","
        << "\"matchedFamily\":" << json::Quote(report.matchedFamily) << ","
        << "\"summary\":" << json::Quote(report.summary) << ","
        << "\"meetsMinimumArm64\":" << (report.meetsMinimumArm64 ? "true" : "false") << ","
        << "\"meetsMinimumRam\":" << (report.meetsMinimumRam ? "true" : "false") << ","
        << "\"meetsRecommendedRam\":" << (report.meetsRecommendedRam ? "true" : "false") << ","
        << "\"meetsMinimumStorage\":" << (report.meetsMinimumStorage ? "true" : "false") << ","
        << "\"meetsHostVulkan\":" << (report.meetsHostVulkan ? "true" : "false") << ","
        << "\"blockers\":";
    writeArr(oss, report.blockers);
    oss << ",\"recommendations\":";
    writeArr(oss, report.recommendations);
    oss << ",\"evidence\":";
    writeArr(oss, report.evidence);
    oss << "}";
    return oss.str();
}

std::string CompatibilityDatabase::ProfilesToJson() const {
    std::ostringstream oss;
    oss << "[";
    for (size_t i = 0; i < profiles_.size(); ++i) {
        if (i > 0) oss << ",";
        const auto& p = profiles_[i];
        oss << "{"
            << "\"id\":" << json::Quote(p.id) << ","
            << "\"family\":" << json::Quote(p.family) << ","
            << "\"socPattern\":" << json::Quote(p.socPattern) << ","
            << "\"gpuFamily\":" << json::Quote(p.gpuFamily) << ","
            << "\"expectedHypervisor\":" << json::Quote(p.expectedHypervisor) << ","
            << "\"documentedStatus\":" << json::Quote(ToString(p.documentedStatus)) << ","
            << "\"windowsBootVerified\":" << (p.windowsBootVerified ? "true" : "false") << ","
            << "\"gpuAccelVerified\":" << (p.gpuAccelVerified ? "true" : "false") << ","
            << "\"evidence\":" << json::Quote(p.evidence) << ","
            << "\"notes\":" << json::Quote(p.notes)
            << "}";
    }
    oss << "]";
    return oss.str();
}

} // namespace windroid
