#pragma once

#include "windroid/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace windroid {

// Strictly read-only analysis of an unmodified official Windows 11 ARM64 ISO
// using public standards: ISO-9660 El Torito, ECMA-167 UDF AVDP, FAT12/16 EFI boot image,
// and PE32+ (AArch64 0xAA64) / Authenticode security directory inspection.
// Never modifies, patches, extracts, or bypasses Windows security/signature checks.
struct IsoBootAnalysis {
    std::string path;
    uint64_t fileSizeBytes = 0;

    // ISO-9660 & El Torito
    bool hasElToritoBootRecord = false;
    uint32_t bootCatalogLba = 0;
    bool bootCatalogValid = false;
    bool hasUefiBootEntry = false;
    uint8_t uefiPlatformId = 0;
    uint32_t bootImageLba = 0;
    uint32_t bootImageSectorCount = 0; // 512-byte virtual sectors

    // ECMA-167 UDF
    bool hasUdfAvdp = false;
    uint32_t udfMainVdsLba = 0;
    uint32_t udfMainVdsLength = 0;

    // Read-only UEFI Bootloader (EFI/BOOT/BOOTAA64.EFI) PE32+ check
    bool foundEfiBootAa64 = false;
    bool pe32PlusValid = false;
    uint16_t peMachine = 0;       // 0xAA64 = ARM64
    uint16_t peSubsystem = 0;     // 10 = EFI_APPLICATION
    bool hasAuthenticodeTable = false; // Signature directory present (no bypass)
    uint32_t authenticodeSizeBytes = 0;
    uint32_t bootloaderSizeBytes = 0;

    // Honest no-QEMU native execution feasibility
    bool genuineArm64UefiIso = false;
    bool canRunDirectlyWithoutHypervisor = false; // Always false for genuine Windows NT kernel
    std::vector<std::string> nativeRequirements;
    std::string summary;
};

class IsoBootAnalyzer {
public:
    static Result<IsoBootAnalysis> AnalyzeIsoFile(const std::string& path);

    // Pure buffer parsers for deterministic unit tests.
    static bool ParseElToritoBootRecord(const uint8_t sector[2048], uint32_t& outCatalogLba);
    static bool ParseElToritoCatalog(const uint8_t sector[2048], IsoBootAnalysis& out);
    static bool ParseUdfAvdp(const uint8_t sector[2048], IsoBootAnalysis& out);
    static bool ParsePe32PlusArm64Efi(const uint8_t* data, size_t size, IsoBootAnalysis& out);

    static std::string ToJson(const IsoBootAnalysis& analysis);
};

} // namespace windroid
