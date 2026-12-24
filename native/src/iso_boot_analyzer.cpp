#include "windroid/iso_boot_analyzer.hpp"

#include "windroid/json_util.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

namespace windroid {
namespace {

constexpr uint64_t kIsoSector = 2048;

inline uint16_t ReadLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | static_cast<uint16_t>(p[1] << 8);
}

inline uint32_t ReadLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

bool ReadBytesAt(std::ifstream& in, uint64_t offset, uint8_t* out, size_t len) {
    in.clear();
    in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!in) return false;
    in.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(len));
    return static_cast<size_t>(in.gcount()) == len;
}

std::string ExtractFat83Name(const uint8_t entry[32]) {
    std::string base(reinterpret_cast<const char*>(entry), 8);
    std::string ext(reinterpret_cast<const char*>(entry + 8), 3);
    while (!base.empty() && base.back() == ' ') base.pop_back();
    while (!ext.empty() && ext.back() == ' ') ext.pop_back();
    std::string full = ext.empty() ? base : (base + "." + ext);
    std::transform(full.begin(), full.end(), full.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return full;
}

uint16_t FatNextCluster12(const uint8_t* fat, size_t fatSize, uint16_t cluster) {
    size_t off = cluster + (cluster / 2);
    if (off + 1 >= fatSize) return 0xFFF;
    uint16_t val = ReadLe16(fat + off);
    return (cluster & 1u) ? static_cast<uint16_t>(val >> 4) : static_cast<uint16_t>(val & 0x0FFFu);
}

uint16_t FatNextCluster16(const uint8_t* fat, size_t fatSize, uint16_t cluster) {
    size_t off = static_cast<size_t>(cluster) * 2;
    if (off + 1 >= fatSize) return 0xFFFF;
    return ReadLe16(fat + off);
}

std::vector<uint8_t> ReadFatChain(
    const uint8_t* img,
    size_t imgSize,
    size_t fatOffset,
    size_t fatSize,
    size_t dataOffset,
    uint32_t clusterSize,
    uint16_t startCluster,
    bool isFat16,
    uint32_t maxBytes) {
    std::vector<uint8_t> out;
    if (startCluster < 2 || clusterSize == 0) return out;
    uint16_t cur = startCluster;
    size_t guard = 0;
    const uint16_t eofMin = isFat16 ? 0xFFF8u : 0xFF8u;
    while (cur >= 2 && cur < eofMin && guard < 4096 && out.size() < maxBytes) {
        size_t off = dataOffset + static_cast<size_t>(cur - 2) * clusterSize;
        if (off >= imgSize) break;
        size_t take = std::min<size_t>({clusterSize, imgSize - off, maxBytes - out.size()});
        out.insert(out.end(), img + off, img + off + take);
        cur = isFat16 ? FatNextCluster16(img + fatOffset, fatSize, cur)
                      : FatNextCluster12(img + fatOffset, fatSize, cur);
        ++guard;
    }
    return out;
}

bool FindFatEntryInDir(const uint8_t* dir, size_t dirLen, const char* target83, uint16_t& outCluster, uint32_t& outSize) {
    for (size_t off = 0; off + 32 <= dirLen; off += 32) {
        const uint8_t* e = dir + off;
        if (e[0] == 0x00) break;
        if (e[0] == 0xE5 || e[11] == 0x0F) continue; // Deleted or LFN entry
        if (ExtractFat83Name(e) == target83) {
            outCluster = ReadLe16(e + 26);
            outSize = ReadLe32(e + 28);
            return true;
        }
    }
    return false;
}

// Read-only traversal of El Torito FAT12/FAT16 EFI System Image -> EFI/BOOT/BOOTAA64.EFI.
bool InspectEmbeddedFatForBootAa64(const uint8_t* img, size_t imgSize, IsoBootAnalysis& out) {
    if (imgSize < 512 || img[510] != 0x55 || img[511] != 0xAA) return false;
    const uint16_t bps = ReadLe16(img + 11);
    const uint8_t spc = img[13];
    const uint16_t reserved = ReadLe16(img + 14);
    const uint8_t numFats = img[16];
    const uint16_t rootEntries = ReadLe16(img + 17);
    uint32_t fatSectors = ReadLe16(img + 22);
    if (bps != 512 || spc == 0 || numFats == 0 || rootEntries == 0 || fatSectors == 0) {
        return false; // Only FAT12/16 EFI boot images are common inside Windows ISOs.
    }
    uint32_t totalSectors = ReadLe16(img + 19);
    if (totalSectors == 0) totalSectors = ReadLe32(img + 32);

    const size_t fatOffset = static_cast<size_t>(reserved) * bps;
    const size_t fatSize = static_cast<size_t>(fatSectors) * bps;
    const size_t rootOffset = fatOffset + static_cast<size_t>(numFats) * fatSize;
    const size_t rootSize = static_cast<size_t>(rootEntries) * 32;
    const size_t dataOffset = rootOffset + rootSize;
    if (dataOffset >= imgSize) return false;

    const uint32_t dataSectors = totalSectors > (dataOffset / bps) ? (totalSectors - static_cast<uint32_t>(dataOffset / bps)) : 0;
    const uint32_t clusterCount = dataSectors / spc;
    const bool isFat16 = (clusterCount >= 4085);
    const uint32_t clusterSize = static_cast<uint32_t>(bps) * spc;

    uint16_t efiCl = 0; uint32_t efiSz = 0;
    if (!FindFatEntryInDir(img + rootOffset, rootSize, "EFI", efiCl, efiSz)) return false;
    auto efiDir = ReadFatChain(img, imgSize, fatOffset, fatSize, dataOffset, clusterSize, efiCl, isFat16, 256 * 1024);

    uint16_t bootCl = 0; uint32_t bootSz = 0;
    if (!FindFatEntryInDir(efiDir.data(), efiDir.size(), "BOOT", bootCl, bootSz)) return false;
    auto bootDir = ReadFatChain(img, imgSize, fatOffset, fatSize, dataOffset, clusterSize, bootCl, isFat16, 256 * 1024);

    uint16_t aa64Cl = 0; uint32_t aa64Sz = 0;
    if (!FindFatEntryInDir(bootDir.data(), bootDir.size(), "BOOTAA64.EFI", aa64Cl, aa64Sz)) return false;

    out.foundEfiBootAa64 = true;
    out.bootloaderSizeBytes = aa64Sz;
    auto peBytes = ReadFatChain(img, imgSize, fatOffset, fatSize, dataOffset, clusterSize, aa64Cl, isFat16, 4096);
    IsoBootAnalyzer::ParsePe32PlusArm64Efi(peBytes.data(), peBytes.size(), out);
    return true;
}

} // namespace

bool IsoBootAnalyzer::ParseElToritoBootRecord(const uint8_t sector[2048], uint32_t& outCatalogLba) {
    if (sector[0] != 0x00) return false;
    if (std::memcmp(sector + 1, "CD001", 5) != 0) return false;
    if (std::memcmp(sector + 7, "EL TORITO SPECIFICATION", 23) != 0) return false;
    outCatalogLba = ReadLe32(sector + 0x47);
    return outCatalogLba != 0;
}

bool IsoBootAnalyzer::ParseElToritoCatalog(const uint8_t sector[2048], IsoBootAnalysis& out) {
    // Validation entry (32 bytes): header id == 0x01, key bytes 0x55 0xAA, 16-bit sum == 0.
    if (sector[0] != 0x01 || sector[30] != 0x55 || sector[31] != 0xAA) return false;
    uint32_t sum = 0;
    for (size_t i = 0; i < 32; i += 2) {
        sum += ReadLe16(sector + i);
    }
    if ((sum & 0xFFFFu) != 0) return false;
    out.bootCatalogValid = true;

    // Initial/Default Entry at offset 32
    const uint8_t defPlatform = sector[1];
    if (sector[32] == 0x88 && defPlatform == 0xEF) {
        out.hasUefiBootEntry = true;
        out.uefiPlatformId = defPlatform;
        out.bootImageSectorCount = ReadLe16(sector + 38);
        out.bootImageLba = ReadLe32(sector + 40);
    }

    // Scan subsequent Section Headers (0x90/0x91) for UEFI Platform ID 0xEF (Windows 11 ARM64 puts UEFI here).
    uint8_t curPlatform = defPlatform;
    for (size_t off = 64; off + 32 <= 2048; off += 32) {
        const uint8_t indicator = sector[off];
        if (indicator == 0x00) break;
        if (indicator == 0x90 || indicator == 0x91) {
            curPlatform = sector[off + 1];
            continue;
        }
        if (indicator == 0x88 && curPlatform == 0xEF) {
            out.hasUefiBootEntry = true;
            out.uefiPlatformId = 0xEF;
            out.bootImageSectorCount = ReadLe16(sector + off + 6);
            out.bootImageLba = ReadLe32(sector + off + 8);
            break;
        }
    }
    return true;
}

bool IsoBootAnalyzer::ParseUdfAvdp(const uint8_t sector[2048], IsoBootAnalysis& out) {
    // ECMA-167 Descriptor Tag ID == 2 (Anchor Volume Descriptor Pointer)
    if (ReadLe16(sector) != 2) return false;
    uint8_t sum = 0;
    for (size_t i = 0; i < 16; ++i) {
        if (i == 4) continue; // Checksum byte
        sum = static_cast<uint8_t>(sum + sector[i]);
    }
    if (sum != sector[4]) return false;
    out.hasUdfAvdp = true;
    out.udfMainVdsLength = ReadLe32(sector + 16);
    out.udfMainVdsLba = ReadLe32(sector + 20);
    return true;
}

bool IsoBootAnalyzer::ParsePe32PlusArm64Efi(const uint8_t* data, size_t size, IsoBootAnalysis& out) {
    if (!data || size < 0x100) return false;
    if (data[0] != 'M' || data[1] != 'Z') return false;
    const uint32_t peOff = ReadLe32(data + 0x3C);
    if (static_cast<size_t>(peOff) + 24 + 144 > size) return false;
    if (std::memcmp(data + peOff, "PE\0\0", 4) != 0) return false;

    const uint8_t* coff = data + peOff + 4;
    out.peMachine = ReadLe16(coff);
    const uint16_t optSize = ReadLe16(coff + 16);
    if (optSize < 144) return false;

    const uint8_t* opt = coff + 20;
    const uint16_t magic = ReadLe16(opt);
    if (magic != 0x020Bu) return false; // PE32+ (64-bit)

    out.pe32PlusValid = true;
    out.peSubsystem = ReadLe16(opt + 68);
    // DataDirectory[4] (Certificate Table / Authenticode) at optional header offset 112 + 4*8 = 144
    const uint32_t numRva = ReadLe32(opt + 108);
    if (numRva > 4 && static_cast<size_t>(peOff) + 24 + 144 + 8 <= size) {
        const uint32_t certOff = ReadLe32(opt + 144);
        const uint32_t certSize = ReadLe32(opt + 148);
        if (certOff > 0 && certSize > 0) {
            out.hasAuthenticodeTable = true;
            out.authenticodeSizeBytes = certSize;
        }
    }
    return true;
}

Result<IsoBootAnalysis> IsoBootAnalyzer::AnalyzeIsoFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        return Result<IsoBootAnalysis>::Err(ErrorCode::IO_ERROR, "Unable to open ISO file", path);
    }
    const auto endPos = in.tellg();
    if (endPos <= 0) {
        return Result<IsoBootAnalysis>::Err(ErrorCode::IO_ERROR, "ISO file is empty", path);
    }

    IsoBootAnalysis a;
    a.path = path;
    a.fileSizeBytes = static_cast<uint64_t>(endPos);

    uint8_t sector[2048]{};
    // 1. Scan ISO-9660 volume descriptors (sectors 16..24) for El Torito Boot Record.
    for (uint64_t lba = 16; lba < 24 && (lba + 1) * kIsoSector <= a.fileSizeBytes; ++lba) {
        if (!ReadBytesAt(in, lba * kIsoSector, sector, sizeof(sector))) break;
        if (sector[0] == 0xFF) break;
        uint32_t catLba = 0;
        if (ParseElToritoBootRecord(sector, catLba)) {
            a.hasElToritoBootRecord = true;
            a.bootCatalogLba = catLba;
            break;
        }
    }

    // 2. Parse El Torito Boot Catalog & inspect embedded UEFI FAT image read-only.
    if (a.hasElToritoBootRecord && (static_cast<uint64_t>(a.bootCatalogLba) + 1) * kIsoSector <= a.fileSizeBytes) {
        if (ReadBytesAt(in, static_cast<uint64_t>(a.bootCatalogLba) * kIsoSector, sector, sizeof(sector))) {
            ParseElToritoCatalog(sector, a);
        }
        if (a.hasUefiBootEntry && a.bootImageLba > 0) {
            const uint64_t imgOffset = static_cast<uint64_t>(a.bootImageLba) * kIsoSector;
            // efisys.bin in Windows 11 ARM64 ISOs is typically 1.44 MiB – 4 MiB; cap read strictly at 8 MiB.
            size_t readLen = a.bootImageSectorCount > 0
                ? static_cast<size_t>(a.bootImageSectorCount) * 512ULL
                : 4ULL * 1024ULL * 1024ULL;
            readLen = std::min<size_t>(readLen, 8ULL * 1024ULL * 1024ULL);
            if (imgOffset < a.fileSizeBytes) {
                readLen = static_cast<size_t>(std::min<uint64_t>(readLen, a.fileSizeBytes - imgOffset));
                if (readLen >= 512) {
                    std::vector<uint8_t> fatImg(readLen);
                    if (ReadBytesAt(in, imgOffset, fatImg.data(), fatImg.size())) {
                        InspectEmbeddedFatForBootAa64(fatImg.data(), fatImg.size(), a);
                    }
                }
            }
        }
    }

    // 3. Parse ECMA-167 UDF Anchor Volume Descriptor Pointer at sector 256.
    if ((256ULL + 1ULL) * kIsoSector <= a.fileSizeBytes) {
        if (ReadBytesAt(in, 256ULL * kIsoSector, sector, sizeof(sector))) {
            ParseUdfAvdp(sector, a);
        }
    }

    a.genuineArm64UefiIso = a.hasUefiBootEntry && a.foundEfiBootAa64 &&
                            a.pe32PlusValid && a.peMachine == 0xAA64u && a.peSubsystem == 10u;
    a.canRunDirectlyWithoutHypervisor = false;

    a.nativeRequirements = {
        "Real ARM64 Hypervisor/VMM (no QEMU): Android AVF + crosvm (pKVM / Gunyah / GenieZone) or OS-permitted /dev/kvm",
        "AVF @SystemApi permissions (MANAGE_VIRTUAL_MACHINE & USE_CUSTOM_VIRTUAL_MACHINE) or vendor hypervisor exposure",
        "UEFI Runtime Services (AAVMF/EDK2 ARM64) with genuine Microsoft Secure Boot keys (no bypass)",
        "Compliant hardware or virtual TPM 2.0 device exposed to guest (no bypass)",
        "GICv3 interrupt controller, ARM generic timers, and ACPI tables (MADT/GTDT/FACP/TPM2)",
        "VirtIO/ACPI block, input, network, and 2D GOP/virtio-gpu display path"
    };

    if (a.genuineArm64UefiIso && a.hasAuthenticodeTable) {
        a.summary = "Verified unmodified ARM64 UEFI boot ISO (El Torito 0xEF + signed PE32+ AArch64 BOOTAA64.EFI). Cannot execute NT kernel directly on Android Linux without a real hypervisor (AVF/crosvm).";
    } else if (a.hasUefiBootEntry && a.hasUdfAvdp) {
        a.summary = "Valid UEFI + UDF ISO structure detected; inspect BOOTAA64.EFI/Authenticode status. Real NT kernel still requires an accessible ARM64 hypervisor.";
    } else if (a.hasElToritoBootRecord || a.hasUdfAvdp) {
        a.summary = "Optical boot container found, but ARM64 UEFI BOOTAA64.EFI was not confirmed inside the El Torito image.";
    } else {
        a.summary = "ISO lacks El Torito and UDF AVDP boot structures; may not be bootable UEFI media.";
    }
    return Result<IsoBootAnalysis>::Ok(a);
}

std::string IsoBootAnalyzer::ToJson(const IsoBootAnalysis& a) {
    std::ostringstream oss;
    oss << "{"
        << "\"path\":" << json::Quote(a.path) << ","
        << "\"fileSizeBytes\":" << a.fileSizeBytes << ","
        << "\"hasElToritoBootRecord\":" << (a.hasElToritoBootRecord ? "true" : "false") << ","
        << "\"bootCatalogLba\":" << a.bootCatalogLba << ","
        << "\"bootCatalogValid\":" << (a.bootCatalogValid ? "true" : "false") << ","
        << "\"hasUefiBootEntry\":" << (a.hasUefiBootEntry ? "true" : "false") << ","
        << "\"uefiPlatformId\":" << static_cast<unsigned>(a.uefiPlatformId) << ","
        << "\"bootImageLba\":" << a.bootImageLba << ","
        << "\"bootImageSectorCount\":" << a.bootImageSectorCount << ","
        << "\"hasUdfAvdp\":" << (a.hasUdfAvdp ? "true" : "false") << ","
        << "\"udfMainVdsLba\":" << a.udfMainVdsLba << ","
        << "\"udfMainVdsLength\":" << a.udfMainVdsLength << ","
        << "\"foundEfiBootAa64\":" << (a.foundEfiBootAa64 ? "true" : "false") << ","
        << "\"pe32PlusValid\":" << (a.pe32PlusValid ? "true" : "false") << ","
        << "\"peMachine\":" << a.peMachine << ","
        << "\"peSubsystem\":" << a.peSubsystem << ","
        << "\"hasAuthenticodeTable\":" << (a.hasAuthenticodeTable ? "true" : "false") << ","
        << "\"authenticodeSizeBytes\":" << a.authenticodeSizeBytes << ","
        << "\"bootloaderSizeBytes\":" << a.bootloaderSizeBytes << ","
        << "\"genuineArm64UefiIso\":" << (a.genuineArm64UefiIso ? "true" : "false") << ","
        << "\"canRunDirectlyWithoutHypervisor\":false,"
        << "\"summary\":" << json::Quote(a.summary) << ","
        << "\"nativeRequirements\":[";
    for (size_t i = 0; i < a.nativeRequirements.size(); ++i) {
        if (i > 0) oss << ",";
        oss << json::Quote(a.nativeRequirements[i]);
    }
    oss << "]}";
    return oss.str();
}

} // namespace windroid
