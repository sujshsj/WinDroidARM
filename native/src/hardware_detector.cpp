#include "windroid/hardware_detector.hpp"

#include "windroid/json_util.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <thread>
#include <unistd.h>

#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

namespace windroid {
namespace {

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string ReadFileText(const std::string& path) {
    std::ifstream in(path);
    if (!in) return {};
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

std::string ReadSystemProp(const char* name) {
#ifdef __ANDROID__
    char buf[PROP_VALUE_MAX]{};
    int len = __system_property_get(name, buf);
    if (len > 0) return std::string(buf, static_cast<size_t>(len));
#else
    (void)name;
#endif
    return {};
}

bool ProbeCharDevice(const char* path, int32_t& outErrno) {
    struct stat st{};
    if (stat(path, &st) != 0) {
        outErrno = errno;
        return false;
    }
    if (access(path, R_OK | W_OK) != 0) {
        outErrno = errno;
        return true; // Exists, but not accessible by this process.
    }
    outErrno = 0;
    return true;
}

} // namespace

bool HardwareDetector::IsArm64Arch(const std::string& arch) {
    const std::string lower = ToLower(arch);
    return lower == "aarch64" || lower == "arm64-v8a" || lower == "arm64" || lower.find("arm64") != std::string::npos;
}

std::string HardwareDetector::InferChipsetVendor(const std::string& socName, const std::string& hardware) {
    const std::string combined = ToLower(socName + " " + hardware);
    if (combined.find("qualcomm") != std::string::npos ||
        combined.find("snapdragon") != std::string::npos ||
        combined.find("qcom") != std::string::npos ||
        combined.find("sm8") != std::string::npos ||
        combined.find("sm7") != std::string::npos ||
        combined.find("sm6") != std::string::npos ||
        combined.find("sm4") != std::string::npos ||
        combined.find("sdm") != std::string::npos ||
        combined.find("qcm") != std::string::npos ||
        combined.find("qcs") != std::string::npos) {
        return "Qualcomm";
    }
    if (combined.find("mediatek") != std::string::npos ||
        combined.find("dimensity") != std::string::npos ||
        combined.find("helio") != std::string::npos ||
        combined.find("mt6") != std::string::npos ||
        combined.find("mt8") != std::string::npos) {
        return "MediaTek";
    }
    if (combined.find("tensor") != std::string::npos ||
        combined.find("gs101") != std::string::npos ||
        combined.find("gs201") != std::string::npos ||
        combined.find("zuma") != std::string::npos) {
        return "Google";
    }
    if (combined.find("exynos") != std::string::npos ||
        combined.find("s5e") != std::string::npos ||
        combined.find("samsung") != std::string::npos) {
        return "Samsung";
    }
    if (combined.find("intel") != std::string::npos || combined.find("amd") != std::string::npos || combined.find("x86") != std::string::npos) {
        return "x86 Vendor";
    }
    return "Unknown";
}

void HardwareDetector::ParseCpuInfo(const std::string& cpuInfoText, HardwareInfo& out) {
    std::istringstream iss(cpuInfoText);
    std::string line;
    int32_t processorCount = 0;
    std::set<std::string> features;

    while (std::getline(iss, line)) {
        const auto pos = line.find(':');
        if (pos == std::string::npos) continue;
        const std::string key = ToLower(Trim(line.substr(0, pos)));
        const std::string val = Trim(line.substr(pos + 1));

        if (key == "processor") {
            ++processorCount;
        } else if (key == "hardware" && out.hardware.empty()) {
            out.hardware = val;
        } else if (key == "model name" && out.socName.empty()) {
            out.socName = val;
        } else if (key == "features" || key == "flags") {
            std::istringstream fss(val);
            std::string tok;
            while (fss >> tok) {
                features.insert(tok);
            }
        }
    }

    if (processorCount > 0) {
        out.cpuCoreCount = processorCount;
    }
    out.cpuFeatures.assign(features.begin(), features.end());
    // Heuristic indicators for hardware virt capability (EL2/KVM host support is confirmed by hypervisor nodes).
    if (features.count("vmx") || features.count("svm") || features.count("asimd") || features.count("fp")) {
        if (out.isArm64 && (features.count("asimd") || features.count("fp"))) {
            // ARMv8+ AArch64 architectures mandate EL2 in many modern cores, but never assume enabled.
            out.hasVirtExtensions = out.hypervisorVmSupported || out.hasDevKvm || out.hasDevGunyah || out.hasDevGzvm;
        }
    }
}

void HardwareDetector::ParseMemInfo(const std::string& memInfoText, HardwareInfo& out) {
    std::istringstream iss(memInfoText);
    std::string line;
    uint64_t memFreeKb = 0;
    while (std::getline(iss, line)) {
        std::istringstream lss(line);
        std::string key;
        uint64_t kb = 0;
        if (!(lss >> key >> kb)) continue;
        if (key == "MemTotal:") {
            out.totalRamBytes = kb * 1024ULL;
        } else if (key == "MemAvailable:") {
            out.availableRamBytes = kb * 1024ULL;
        } else if (key == "MemFree:") {
            memFreeKb = kb;
        }
    }
    if (out.availableRamBytes == 0 && memFreeKb > 0) {
        out.availableRamBytes = memFreeKb * 1024ULL;
    }
}

HardwareInfo HardwareDetector::Detect(const std::string& storagePath) {
    HardwareInfo info;

    struct utsname uts{};
    if (uname(&uts) == 0) {
        info.cpuArchitecture = uts.machine;
        info.kernelVersion = std::string(uts.release);
        info.isArm64 = IsArm64Arch(info.cpuArchitecture);
    }

    info.cpuCoreCount = static_cast<int32_t>(std::thread::hardware_concurrency());
    ParseCpuInfo(ReadFileText("/proc/cpuinfo"), info);
    ParseMemInfo(ReadFileText("/proc/meminfo"), info);

    struct statvfs vfs{};
    if (statvfs(storagePath.c_str(), &vfs) == 0) {
        info.totalStorageBytes = static_cast<uint64_t>(vfs.f_blocks) * static_cast<uint64_t>(vfs.f_frsize);
        info.availableStorageBytes = static_cast<uint64_t>(vfs.f_bavail) * static_cast<uint64_t>(vfs.f_frsize);
    }

    // Android properties (safe read-only properties).
    const std::string propManu = ReadSystemProp("ro.product.manufacturer");
    const std::string propModel = ReadSystemProp("ro.product.model");
    const std::string propSoc = ReadSystemProp("ro.soc.model");
    const std::string propPlatform = ReadSystemProp("ro.board.platform");
    const std::string propRelease = ReadSystemProp("ro.build.version.release");
    const std::string propSdk = ReadSystemProp("ro.build.version.sdk");
    const std::string propHyp = ReadSystemProp("ro.boot.hypervisor.version");
    const std::string propHypVm = ReadSystemProp("ro.boot.hypervisor.vm.supported");
    const std::string propHypPvm = ReadSystemProp("ro.boot.hypervisor.protected_vm.supported");

    if (!propManu.empty()) info.manufacturer = propManu;
    if (!propModel.empty()) info.model = propModel;
    if (!propSoc.empty()) info.socName = propSoc;
    else if (info.socName.empty() && !propPlatform.empty()) info.socName = propPlatform;
    if (!propRelease.empty()) info.androidVersion = propRelease;
    if (!propSdk.empty()) info.apiLevel = std::atoi(propSdk.c_str());
    info.hypervisorProperty = propHyp;
    info.hypervisorVmSupported = (propHypVm == "1" || propHypVm == "true");
    info.hypervisorProtectedVmSupported = (propHypPvm == "1" || propHypPvm == "true");

    struct stat st{};
    info.avfApexPresent = (stat("/apex/com.android.virt", &st) == 0);

    info.hasDevKvm = ProbeCharDevice("/dev/kvm", info.devKvmErrno);
    info.hasDevGunyah = ProbeCharDevice("/dev/gunyah", info.devGunyahErrno);
    info.hasDevGzvm = ProbeCharDevice("/dev/gzvm", info.devGzvmErrno);
    info.hasVirtExtensions = info.hypervisorVmSupported || info.hasDevKvm || info.hasDevGunyah || info.hasDevGzvm;

    info.chipsetVendor = InferChipsetVendor(info.socName, info.hardware);

    if (!info.isArm64) {
        info.limitations.push_back("Host CPU architecture is " + info.cpuArchitecture + ", not ARM64 (aarch64/arm64-v8a).");
    }
    if (info.hasDevKvm && info.devKvmErrno != 0) {
        info.limitations.push_back("/dev/kvm exists but is inaccessible to this process (errno=" + std::to_string(info.devKvmErrno) + ": " + std::strerror(info.devKvmErrno) + ").");
    }
    if (info.hasDevGunyah && info.devGunyahErrno != 0) {
        info.limitations.push_back("/dev/gunyah exists but is inaccessible to this process (errno=" + std::to_string(info.devGunyahErrno) + ": " + std::strerror(info.devGunyahErrno) + ").");
    }
    if (info.hasDevGzvm && info.devGzvmErrno != 0) {
        info.limitations.push_back("/dev/gzvm exists but is inaccessible to this process (errno=" + std::to_string(info.devGzvmErrno) + ": " + std::strerror(info.devGzvmErrno) + ").");
    }
    if (info.avfApexPresent && !info.avfManagePermission) {
        info.limitations.push_back("AVF APEX is present, but app lacks MANAGE_VIRTUAL_MACHINE runtime permission.");
    }
    return info;
}

void HardwareDetector::ApplyAndroidHints(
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
    bool avfCustomPerm) {
    if (!manufacturer.empty()) info.manufacturer = manufacturer;
    if (!model.empty()) info.model = model;
    if (!socName.empty() && socName != "Unknown") info.socName = socName;
    if (!board.empty() && info.hardware.empty()) info.hardware = board;
    if (!primaryAbi.empty()) {
        info.cpuArchitecture = primaryAbi;
        info.isArm64 = IsArm64Arch(primaryAbi);
    }
    if (!androidRelease.empty()) info.androidVersion = androidRelease;
    if (sdkInt > 0) info.apiLevel = sdkInt;
    if (totalRamBytes > 0) info.totalRamBytes = totalRamBytes;
    if (availRamBytes > 0) info.availableRamBytes = availRamBytes;
    if (totalStorageBytes > 0) info.totalStorageBytes = totalStorageBytes;
    if (availStorageBytes > 0) info.availableStorageBytes = availStorageBytes;
    info.avfManagePermission = avfManagePerm;
    info.avfCustomVmPermission = avfCustomPerm;
    info.chipsetVendor = InferChipsetVendor(info.socName, info.hardware);

    info.limitations.erase(
        std::remove_if(info.limitations.begin(), info.limitations.end(), [](const std::string& s) {
            return s.find("MANAGE_VIRTUAL_MACHINE") != std::string::npos;
        }),
        info.limitations.end());
    if (info.avfApexPresent && !info.avfManagePermission) {
        info.limitations.push_back("AVF APEX is present, but app lacks MANAGE_VIRTUAL_MACHINE runtime permission.");
    }
}

std::string HardwareDetector::ToJson(const HardwareInfo& info) {
    std::ostringstream oss;
    oss << "{"
        << "\"manufacturer\":" << json::Quote(info.manufacturer) << ","
        << "\"model\":" << json::Quote(info.model) << ","
        << "\"socName\":" << json::Quote(info.socName) << ","
        << "\"hardware\":" << json::Quote(info.hardware) << ","
        << "\"chipsetVendor\":" << json::Quote(info.chipsetVendor) << ","
        << "\"cpuArchitecture\":" << json::Quote(info.cpuArchitecture) << ","
        << "\"isArm64\":" << (info.isArm64 ? "true" : "false") << ","
        << "\"cpuCoreCount\":" << info.cpuCoreCount << ","
        << "\"hasVirtExtensions\":" << (info.hasVirtExtensions ? "true" : "false") << ","
        << "\"androidVersion\":" << json::Quote(info.androidVersion) << ","
        << "\"apiLevel\":" << info.apiLevel << ","
        << "\"kernelVersion\":" << json::Quote(info.kernelVersion) << ","
        << "\"totalRamBytes\":" << info.totalRamBytes << ","
        << "\"availableRamBytes\":" << info.availableRamBytes << ","
        << "\"totalStorageBytes\":" << info.totalStorageBytes << ","
        << "\"availableStorageBytes\":" << info.availableStorageBytes << ","
        << "\"hasDevKvm\":" << (info.hasDevKvm ? "true" : "false") << ","
        << "\"devKvmErrno\":" << info.devKvmErrno << ","
        << "\"hasDevGunyah\":" << (info.hasDevGunyah ? "true" : "false") << ","
        << "\"devGunyahErrno\":" << info.devGunyahErrno << ","
        << "\"hasDevGzvm\":" << (info.hasDevGzvm ? "true" : "false") << ","
        << "\"devGzvmErrno\":" << info.devGzvmErrno << ","
        << "\"hypervisorProperty\":" << json::Quote(info.hypervisorProperty) << ","
        << "\"hypervisorVmSupported\":" << (info.hypervisorVmSupported ? "true" : "false") << ","
        << "\"hypervisorProtectedVmSupported\":" << (info.hypervisorProtectedVmSupported ? "true" : "false") << ","
        << "\"avfApexPresent\":" << (info.avfApexPresent ? "true" : "false") << ","
        << "\"avfManagePermission\":" << (info.avfManagePermission ? "true" : "false") << ","
        << "\"avfCustomVmPermission\":" << (info.avfCustomVmPermission ? "true" : "false") << ","
        << "\"limitations\":[";
    for (size_t i = 0; i < info.limitations.size(); ++i) {
        if (i > 0) oss << ",";
        oss << json::Quote(info.limitations[i]);
    }
    oss << "],\"cpuFeatures\":[";
    for (size_t i = 0; i < info.cpuFeatures.size(); ++i) {
        if (i > 0) oss << ",";
        oss << json::Quote(info.cpuFeatures[i]);
    }
    oss << "]}";
    return oss.str();
}

} // namespace windroid
