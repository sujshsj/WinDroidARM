#pragma once

#include "windroid/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace windroid {

struct UefiFirmwareCatalogEntry {
    std::string id;
    std::string name;
    std::string role;          // "CODE", "VARS_TEMPLATE", or "AVF_PVMFW"
    std::string license;       // Verified SPDX license
    std::string sourceUrl;
    bool supportsSecureBoot = false;
    bool windows11Compatible = false;
    bool bundledInApk = false; // Never bundle unlicensed or 64 MiB blobs inside APK
    std::string notes;
};

struct UefiFirmwareInfo {
    std::string path;
    uint64_t fileSizeBytes = 0;
    bool hasFirmwareVolumeHeader = false; // "_FVH" signature at page-aligned + 0x28
    bool headerChecksumValid = false;
    uint64_t fvLengthBytes = 0;
    std::string fileSystemGuid;
    bool looksLikeCodeImage = false;
    bool looksLikeVarsImage = false;
    bool sizeWithinExpectedBounds = false;
    std::string sha256Hex;
    std::string note;
};

// Validates legitimate user-supplied ARM64 UEFI firmware (e.g., EDK2 AAVMF_CODE.fd / VARS.fd)
// and safely clones read-only VARS templates for per-VM persistent NVRAM.
// Never extracts proprietary firmware or bundles unlicensed blobs.
class UefiFirmwareManager {
public:
    static constexpr uint64_t kMinFirmwareBytes = 64ULL * 1024ULL;
    static constexpr uint64_t kMaxFirmwareBytes = 128ULL * 1024ULL * 1024ULL;

    static Result<UefiFirmwareInfo> InspectFirmwareFile(
        const std::string& path,
        bool computeSha256 = false);

    static Result<UefiFirmwareInfo> InspectFirmwareBuffer(
        const uint8_t* data,
        size_t size,
        const std::string& label = "");

    // Copies a VARS template to a writable per-VM NVRAM file without modifying the source template.
    static ErrorInfo PrepareNvramVarsCopy(
        const std::string& templatePath,
        const std::string& destPath,
        bool overwrite = false);

    static std::vector<UefiFirmwareCatalogEntry> GetLegitimateCatalog();
    static std::string CatalogToJson();
    static std::string ToJson(const UefiFirmwareInfo& info);
};

} // namespace windroid
