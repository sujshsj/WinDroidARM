#include "test_framework.hpp"
#include "windroid/iso_boot_analyzer.hpp"

#include <cstring>
#include <vector>

int main() {
    using namespace windroid;

    // 1. El Torito Boot Record (sector 17)
    uint8_t br[2048]{};
    br[0] = 0x00;
    std::memcpy(br + 1, "CD001", 5);
    std::memcpy(br + 7, "EL TORITO SPECIFICATION", 23);
    br[0x47] = 20; // catalog LBA = 20
    uint32_t catLba = 0;
    W_CHECK(IsoBootAnalyzer::ParseElToritoBootRecord(br, catLba));
    W_CHECK(catLba == 20);

    // 2. El Torito Boot Catalog with UEFI 0xEF section entry
    uint8_t cat[2048]{};
    cat[0] = 0x01; // Validation entry
    cat[1] = 0x00; // Default x86
    cat[30] = 0x55;
    cat[31] = 0xAA;
    // Compute checksum word at offset 28
    uint32_t sum = 0;
    for (size_t i = 0; i < 32; i += 2) {
        if (i == 28) continue;
        sum += static_cast<uint16_t>(cat[i]) | static_cast<uint16_t>(cat[i + 1] << 8);
    }
    uint16_t ck = static_cast<uint16_t>((0x10000u - (sum & 0xFFFFu)) & 0xFFFFu);
    cat[28] = static_cast<uint8_t>(ck & 0xFFu);
    cat[29] = static_cast<uint8_t>(ck >> 8);
    // Section header (final) with UEFI Platform ID 0xEF
    cat[64] = 0x91;
    cat[65] = 0xEF;
    // Section boot entry (bootable, 0x88)
    cat[96] = 0x88;
    cat[102] = 0x00; cat[103] = 0x08; // 2048 virtual sectors
    cat[104] = 0x50;                  // LBA 80

    IsoBootAnalysis a;
    W_CHECK(IsoBootAnalyzer::ParseElToritoCatalog(cat, a));
    W_CHECK(a.bootCatalogValid);
    W_CHECK(a.hasUefiBootEntry);
    W_CHECK(a.uefiPlatformId == 0xEF);
    W_CHECK(a.bootImageLba == 80);
    W_CHECK(a.bootImageSectorCount == 2048);

    // 3. UDF AVDP (ECMA-167 tag id 2 with checksum)
    uint8_t avdp[2048]{};
    avdp[0] = 2; avdp[1] = 0;
    avdp[16] = 0x00; avdp[17] = 0x80; // Main VDS length = 32768
    avdp[20] = 32;                    // Main VDS LBA = 32
    uint8_t tagSum = 0;
    for (size_t i = 0; i < 16; ++i) {
        if (i == 4) continue;
        tagSum = static_cast<uint8_t>(tagSum + avdp[i]);
    }
    avdp[4] = tagSum;
    W_CHECK(IsoBootAnalyzer::ParseUdfAvdp(avdp, a));
    W_CHECK(a.hasUdfAvdp);
    W_CHECK(a.udfMainVdsLba == 32);
    W_CHECK(a.udfMainVdsLength == 32768);

    // 4. Synthetic PE32+ ARM64 EFI_APPLICATION with Authenticode directory
    std::vector<uint8_t> pe(512, 0);
    pe[0] = 'M'; pe[1] = 'Z';
    pe[0x3C] = 0x80;
    std::memcpy(pe.data() + 0x80, "PE\0\0", 4);
    // COFF Machine = 0xAA64 (ARM64)
    pe[0x84] = 0x64; pe[0x85] = 0xAA;
    // SizeOfOptionalHeader = 240
    pe[0x94] = 240;
    // Optional Header Magic = 0x020B (PE32+)
    pe[0x98] = 0x0B; pe[0x99] = 0x02;
    // Subsystem = 10 (EFI_APPLICATION) at opt+68
    pe[0x98 + 68] = 10;
    // NumberOfRvaAndSizes = 16 at opt+108
    pe[0x98 + 108] = 16;
    // DataDirectory[4] (Authenticode) at opt+144
    pe[0x98 + 144] = 0x00; pe[0x98 + 145] = 0x20; // offset
    pe[0x98 + 148] = 0x00; pe[0x98 + 149] = 0x10; // size 4096

    W_CHECK(IsoBootAnalyzer::ParsePe32PlusArm64Efi(pe.data(), pe.size(), a));
    W_CHECK(a.pe32PlusValid);
    W_CHECK(a.peMachine == 0xAA64u);
    W_CHECK(a.peSubsystem == 10u);
    W_CHECK(a.hasAuthenticodeTable);
    W_CHECK(a.authenticodeSizeBytes == 4096u);

    // Non-ARM64 PE32+ must not report 0xAA64
    pe[0x84] = 0x64; pe[0x85] = 0x86; // AMD64
    IsoBootAnalysis x64;
    W_CHECK(IsoBootAnalyzer::ParsePe32PlusArm64Efi(pe.data(), pe.size(), x64));
    W_CHECK(x64.peMachine == 0x8664u);
    W_CHECK(x64.peMachine != 0xAA64u);

    return wtest::Summary("test_iso_boot_analyzer");
}
