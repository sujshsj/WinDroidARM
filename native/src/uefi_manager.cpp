#include "windroid/uefi_manager.hpp"

#include "windroid/iso_verifier.hpp"
#include "windroid/json_util.hpp"
#include "windroid/virtual_disk.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

namespace windroid {
namespace {

inline uint16_t ReadLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | static_cast<uint16_t>(p[1] << 8);
}

inline uint64_t ReadLe64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(p[i]) << (i * 8);
    return v;
}

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Per UEFI PI spec: sum of all 16-bit LE words in the FV header (up to headerLength) must equal 0 mod 65536.
bool VerifyFvHeaderChecksum(const uint8_t* hdr, uint16_t headerLen) {
    if (headerLen < 0x38 || (headerLen % 2) != 0) return false;
    uint32_t sum = 0;
    for (uint16_t off = 0; off < headerLen; off += 2) {
        sum += ReadLe16(hdr + off);
    }
    return (sum & 0xFFFFu) == 0u;
}

} // namespace

Result<UefiFirmwareInfo> UefiFirmwareManager::InspectFirmwareBuffer(
    const uint8_t* data,
    size_t size,
    const std::string& label) {
    if (!data || size == 0) {
        return Result<UefiFirmwareInfo>::Err(ErrorCode::INVALID_ARGUMENT, "Firmware buffer is empty");
    }

    UefiFirmwareInfo info;
    info.path = label;
    info.fileSizeBytes = size;
    info.sizeWithinExpectedBounds = (size >= kMinFirmwareBytes && size <= kMaxFirmwareBytes);

    // UEFI Firmware Volume header has "_FVH" signature at fvBase + 0x28.
    // EDK2 AArch64 VARS images place fvBase at 0x0; CODE images (AAVMF_CODE / QEMU_EFI) place fvBase at 0x1000.
    for (size_t fvBase = 0; fvBase + 0x48 <= size && fvBase <= 0x10000; fvBase += 0x1000) {
        if (std::memcmp(data + fvBase + 0x28, "_FVH", 4) == 0) {
            info.hasFirmwareVolumeHeader = true;
            info.fileSystemGuid = VirtualDiskManager::FormatGuid(data + fvBase + 0x10);
            info.fvLengthBytes = ReadLe64(data + fvBase + 0x20);
            const uint16_t hdrLen = ReadLe16(data + fvBase + 0x30);
            if (hdrLen >= 0x38 && (fvBase + hdrLen) <= size) {
                info.headerChecksumValid = VerifyFvHeaderChecksum(data + fvBase, hdrLen);
            }
            break;
        }
    }

    const std::string lower = ToLower(label);
    if (lower.find("vars") != std::string::npos || lower.find("nvram") != std::string::npos) {
        info.looksLikeVarsImage = true;
    } else if (lower.find("code") != std::string::npos || lower.find("qemu_efi") != std::string::npos || lower.find("aavmf") != std::string::npos) {
        info.looksLikeCodeImage = true;
    }

    // Standard EDK2 NVRAM GUID (FFF12B8D-7696-4C8B-A985-2747075B4F50) identifies VARS images even if renamed.
    if (info.fileSystemGuid == "FFF12B8D-7696-4C8B-A985-2747075B4F50") {
        info.looksLikeVarsImage = true;
        info.looksLikeCodeImage = false;
    } else if (info.hasFirmwareVolumeHeader && !info.looksLikeVarsImage) {
        info.looksLikeCodeImage = true;
    }

    if (info.hasFirmwareVolumeHeader && info.headerChecksumValid && info.sizeWithinExpectedBounds) {
        info.note = info.looksLikeVarsImage
            ? "Valid UEFI NVRAM VARS firmware volume (_FVH checksum OK)."
            : "Valid UEFI CODE firmware volume (_FVH checksum OK). Confirm Secure Boot keys match official Windows 11 policy.";
    } else if (info.hasFirmwareVolumeHeader) {
        info.note = "Found _FVH signature, but checksum or image size validation failed.";
    } else {
        info.note = "Missing EFI Firmware Volume (_FVH) signature at page-aligned offset + 0x28.";
    }
    return Result<UefiFirmwareInfo>::Ok(info);
}

Result<UefiFirmwareInfo> UefiFirmwareManager::InspectFirmwareFile(const std::string& path, bool computeSha256) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return Result<UefiFirmwareInfo>::Err(ErrorCode::IO_ERROR, "Unable to open UEFI firmware file", path);
    }
    const auto endPos = in.tellg();
    if (endPos <= 0) {
        return Result<UefiFirmwareInfo>::Err(ErrorCode::IO_ERROR, "UEFI firmware file is empty", path);
    }
    const uint64_t totalSize = static_cast<uint64_t>(endPos);
    in.seekg(0, std::ios::beg);

    std::vector<uint8_t> header(static_cast<size_t>(std::min<uint64_t>(totalSize, 65536ULL)));
    in.read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(header.size()));
    auto res = InspectFirmwareBuffer(header.data(), header.size(), path);
    if (!res) return res;

    res.Value().fileSizeBytes = totalSize;
    res.Value().sizeWithinExpectedBounds = (totalSize >= kMinFirmwareBytes && totalSize <= kMaxFirmwareBytes);
    if (res.Value().hasFirmwareVolumeHeader && res.Value().headerChecksumValid && res.Value().sizeWithinExpectedBounds) {
        res.Value().note = res.Value().looksLikeVarsImage
            ? "Valid UEFI NVRAM VARS firmware volume (_FVH checksum OK)."
            : "Valid UEFI CODE firmware volume (_FVH checksum OK).";
    }

    if (computeSha256) {
        auto hashRes = IsoVerifier::ComputeFileSha256(path);
        if (!hashRes) return Result<UefiFirmwareInfo>::Err(hashRes.Error());
        res.Value().sha256Hex = hashRes.Value();
    }
    return res;
}

ErrorInfo UefiFirmwareManager::PrepareNvramVarsCopy(
    const std::string& templatePath,
    const std::string& destPath,
    bool overwrite) {
    if (templatePath.empty() || destPath.empty()) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Template and destination VARS paths are required");
    }
    if (!overwrite) {
        std::ifstream exists(destPath, std::ios::binary);
        if (exists.good()) {
            return ErrorInfo::Success(); // Preserve existing VM NVRAM state.
        }
    }
    auto inspect = InspectFirmwareFile(templatePath, false);
    if (!inspect) return inspect.Error();
    if (!inspect.Value().hasFirmwareVolumeHeader) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Source template is not a valid UEFI firmware volume (_FVH)");
    }

    std::ifstream src(templatePath, std::ios::binary);
    if (!src) {
        return ErrorInfo::Make(ErrorCode::IO_ERROR, "Unable to read VARS template", templatePath);
    }
    std::ofstream dst(destPath, std::ios::binary | std::ios::trunc);
    if (!dst) {
        return ErrorInfo::Make(ErrorCode::IO_ERROR, "Unable to create VM NVRAM VARS file", destPath);
    }
    dst << src.rdbuf();
    if (!dst.good()) {
        return ErrorInfo::Make(ErrorCode::IO_ERROR, "Failed writing VM NVRAM VARS copy", destPath);
    }
    return ErrorInfo::Success();
}

std::string UefiFirmwareManager::ToJson(const UefiFirmwareInfo& info) {
    std::ostringstream oss;
    oss << "{"
        << "\"path\":" << json::Quote(info.path) << ","
        << "\"fileSizeBytes\":" << info.fileSizeBytes << ","
        << "\"hasFirmwareVolumeHeader\":" << (info.hasFirmwareVolumeHeader ? "true" : "false") << ","
        << "\"headerChecksumValid\":" << (info.headerChecksumValid ? "true" : "false") << ","
        << "\"fvLengthBytes\":" << info.fvLengthBytes << ","
        << "\"fileSystemGuid\":" << json::Quote(info.fileSystemGuid) << ","
        << "\"looksLikeCodeImage\":" << (info.looksLikeCodeImage ? "true" : "false") << ","
        << "\"looksLikeVarsImage\":" << (info.looksLikeVarsImage ? "true" : "false") << ","
        << "\"sizeWithinExpectedBounds\":" << (info.sizeWithinExpectedBounds ? "true" : "false") << ","
        << "\"sha256Hex\":" << json::Quote(info.sha256Hex) << ","
        << "\"note\":" << json::Quote(info.note)
        << "}";
    return oss.str();
}

std::vector<UefiFirmwareCatalogEntry> UefiFirmwareManager::GetLegitimateCatalog() {
    return {
        {
            "edk2-armvirt-code-sb",
            "TianoCore EDK2 ArmVirtQemu (Secure Boot CODE)",
            "CODE",
            "BSD-2-Clause-Patent",
            "https://github.com/tianocore/edk2",
            true,
            true,
            false,
            "Open-source ARM64 UEFI firmware volume (64 MiB typical; _FVH at 0x1000). Import legally from distribution package (e.g., AAVMF_CODE.ms.fd); never bundled in APK."
        },
        {
            "edk2-armvirt-vars-ms",
            "EDK2 ArmVirt Secure Boot NVRAM Template (VARS)",
            "VARS_TEMPLATE",
            "BSD-2-Clause-Patent + Microsoft public Secure Boot CA objects",
            "https://github.com/microsoft/secureboot_objects",
            true,
            true,
            false,
            "Per-VM writable NVRAM template enrolled with public Microsoft UEFI CA certificates (incl. 2023 CA transition). WinDroid ARM clones per VM and preserves the source template."
        },
        {
            "edk2-armvirt-cloudhv",
            "TianoCore EDK2 ArmVirtCloudHv (AArch64)",
            "CODE",
            "BSD-2-Clause-Patent",
            "https://github.com/tianocore/edk2",
            true,
            false,
            false,
            "PVH/ACPI-oriented EDK2 target relevant to future Rust VMM (crosvm / Cloud Hypervisor) integration research; Windows 11 ARM64 validation pending supported VMM."
        },
        {
            "avf-pvmfw",
            "Android AVF pVM Firmware (pvmfw)",
            "AVF_PVMFW",
            "Apache-2.0",
            "https://android.googlesource.com/platform/packages/modules/Virtualization",
            false,
            false,
            false,
            "System-provided AVF protected VM firmware for Microdroid/Linux workloads only. Does not expose Microsoft Secure Boot UEFI Runtime Services for Windows 11."
        }
    };
}

std::string UefiFirmwareManager::CatalogToJson() {
    auto list = GetLegitimateCatalog();
    std::ostringstream oss;
    oss << "[";
    for (size_t i = 0; i < list.size(); ++i) {
        if (i > 0) oss << ",";
        const auto& e = list[i];
        oss << "{"
            << "\"id\":" << json::Quote(e.id) << ","
            << "\"name\":" << json::Quote(e.name) << ","
            << "\"role\":" << json::Quote(e.role) << ","
            << "\"license\":" << json::Quote(e.license) << ","
            << "\"sourceUrl\":" << json::Quote(e.sourceUrl) << ","
            << "\"supportsSecureBoot\":" << (e.supportsSecureBoot ? "true" : "false") << ","
            << "\"windows11Compatible\":" << (e.windows11Compatible ? "true" : "false") << ","
            << "\"bundledInApk\":" << (e.bundledInApk ? "true" : "false") << ","
            << "\"notes\":" << json::Quote(e.notes)
            << "}";
    }
    oss << "]";
    return oss.str();
}

} // namespace windroid
