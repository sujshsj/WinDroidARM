#include "test_framework.hpp"
#include "windroid/boot_preflight.hpp"
#include "windroid/tpm_interface.hpp"
#include "windroid/uefi_manager.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

static void MakeValidFvBuffer(std::vector<uint8_t>& buf) {
    buf.assign(128 * 1024, 0);
    // Standard EDK2 NVRAM GUID bytes for FFF12B8D-7696-4C8B-A985-2747075B4F50
    const uint8_t guid[16] = {
        0x8D, 0x2B, 0xF1, 0xFF, 0x96, 0x76, 0x8B, 0x4C,
        0xA9, 0x85, 0x27, 0x47, 0x07, 0x5B, 0x4F, 0x50
    };
    std::memcpy(buf.data() + 0x10, guid, 16);
    const uint64_t fvLen = buf.size();
    for (int i = 0; i < 8; ++i) buf[0x20 + i] = static_cast<uint8_t>((fvLen >> (i * 8)) & 0xFFu);
    std::memcpy(buf.data() + 0x28, "_FVH", 4);
    const uint16_t hdrLen = 0x48;
    buf[0x30] = static_cast<uint8_t>(hdrLen & 0xFFu);
    buf[0x31] = static_cast<uint8_t>(hdrLen >> 8);
    // Compute 16-bit LE checksum so total sum mod 65536 == 0
    uint32_t sum = 0;
    for (uint16_t off = 0; off < hdrLen; off += 2) {
        if (off == 0x32) continue;
        sum += static_cast<uint16_t>(buf[off]) | static_cast<uint16_t>(buf[off + 1] << 8);
    }
    const uint16_t cksum = static_cast<uint16_t>((0x10000u - (sum & 0xFFFFu)) & 0xFFFFu);
    buf[0x32] = static_cast<uint8_t>(cksum & 0xFFu);
    buf[0x33] = static_cast<uint8_t>(cksum >> 8);
}

int main() {
    using namespace windroid;

    // 1. UEFI _FVH valid buffer & checksum verification
    std::vector<uint8_t> fvBuf;
    MakeValidFvBuffer(fvBuf);
    auto validFw = UefiFirmwareManager::InspectFirmwareBuffer(fvBuf.data(), fvBuf.size(), "AAVMF_VARS.ms.fd");
    W_CHECK(validFw.HasValue());
    W_CHECK(validFw.Value().hasFirmwareVolumeHeader);
    W_CHECK(validFw.Value().headerChecksumValid);
    W_CHECK(validFw.Value().looksLikeVarsImage);

    // Corrupted checksum detected cleanly
    fvBuf[0x29] = 'X';
    auto badFw = UefiFirmwareManager::InspectFirmwareBuffer(fvBuf.data(), fvBuf.size(), "bad.fd");
    W_CHECK(badFw.HasValue());
    W_CHECK(!badFw.Value().hasFirmwareVolumeHeader);

    // 2. Test cloning real system AAVMF firmware if present (read-only template -> /tmp copy)
    const std::string sysCode = "/usr/share/AAVMF/AAVMF_CODE.ms.fd";
    const std::string sysVars = "/usr/share/AAVMF/AAVMF_VARS.ms.fd";
    const std::string tmpVars = "/tmp/windroid_test_vars_copy.fd";
    std::ifstream chk(sysCode);
    if (chk.good()) {
        auto codeInfo = UefiFirmwareManager::InspectFirmwareFile(sysCode, false);
        W_CHECK(codeInfo.HasValue());
        W_CHECK(codeInfo.Value().hasFirmwareVolumeHeader);
        W_CHECK(codeInfo.Value().headerChecksumValid);
        W_CHECK(UefiFirmwareManager::PrepareNvramVarsCopy(sysVars, tmpVars, true).Ok());
        auto copyInfo = UefiFirmwareManager::InspectFirmwareFile(tmpVars, false);
        W_CHECK(copyInfo.HasValue() && copyInfo.Value().headerChecksumValid);
        std::remove(tmpVars.c_str());
    }

    // 3. TPM probe honesty
    auto tpmMissing = TpmProbe::Probe("/tmp/does_not_exist_swtpm.sock");
    W_CHECK(!tpmMissing.hasSwtpmSocket);

    // 4. BootPreflightChecker — blocked case (typical non-rooted Android phone)
    HardwareInfo hw;
    hw.isArm64 = true;
    hw.cpuArchitecture = "aarch64";
    hw.socName = "SM6375";
    hw.cpuCoreCount = 8;
    hw.totalRamBytes = 8ULL * 1024ULL * 1024ULL * 1024ULL;
    hw.availableStorageBytes = 40ULL * 1024ULL * 1024ULL * 1024ULL;

    GpuInfo gpu;
    gpu.vulkanSupported = true;
    gpu.hasGraphicsQueue = true;
    gpu.hasSwapchainExtension = true;
    gpu.deviceName = "Adreno (TM) 619";
    gpu.deviceApiVersion = (1u << 22) | (3u << 12) | 128u;

    VmBackendInfo blockedBackend;
    blockedBackend.type = BackendType::AVF_PKVM;
    blockedBackend.name = "AVF / pKVM";
    blockedBackend.availability = BackendAvailability::HARDWARE_ONLY_NO_PERMISSION;

    BootPreflightInput input;
    input.vmConfig.vcpuCount = 2;
    input.vmConfig.memoryMb = 4096;
    input.vmConfig.diskSizeGb = 32;

    auto report = BootPreflightChecker::Evaluate(hw, gpu, {blockedBackend}, input);
    W_CHECK(report.totalCount == 10);
    W_CHECK(!report.readyForRealBootTest);
    W_CHECK(report.overallVerdict == "BLOCKED_PLATFORM_OR_ASSETS");
    W_CHECK(report.avfConfigJson.find("\"num_vcpus\": 2") != std::string::npos);
    W_CHECK(report.crosvmNativeCommand.find("crosvm run") != std::string::npos);
    W_CHECK(report.crosvmNativeCommand.find("NO QEMU") != std::string::npos);

    // Disabling Secure Boot / TPM must fail those gates explicitly
    BootPreflightInput bypassAttempt = input;
    bypassAttempt.vmConfig.enableSecureBoot = false;
    bypassAttempt.vmConfig.enableTpm2 = false;
    auto bypassRep = BootPreflightChecker::Evaluate(hw, gpu, {blockedBackend}, bypassAttempt);
    W_CHECK(!bypassRep.readyForRealBootTest);
    bool sbFailed = false, tpmFailed = false;
    for (const auto& g : bypassRep.gates) {
        if (g.id == "secure_boot" && g.status == GateStatus::FAIL) sbFailed = true;
        if (g.id == "tpm2" && g.status == GateStatus::FAIL) tpmFailed = true;
    }
    W_CHECK(sbFailed && tpmFailed);

    // 5. Legitimate UEFI firmware catalog (none bundled in APK, SPDX licenses present)
    auto uefiCat = UefiFirmwareManager::GetLegitimateCatalog();
    W_CHECK(uefiCat.size() >= 4);
    for (const auto& entry : uefiCat) {
        W_CHECK(!entry.bundledInApk);
        W_CHECK(!entry.license.empty());
        W_CHECK(!entry.sourceUrl.empty());
    }
    W_CHECK(UefiFirmwareManager::CatalogToJson().find("BSD-2-Clause-Patent") != std::string::npos);

    // 6. Software TPM 2.0 research catalog & TPM2 header framing validator
    auto tpmCat = TpmProbe::GetSoftwareTpmCatalog();
    W_CHECK(tpmCat.size() >= 4);
    for (const auto& spec : tpmCat) {
        W_CHECK(!spec.usableOnStockAndroidApk);
        W_CHECK(spec.status == "NOT_IMPLEMENTED" || spec.status == "NOT_AVAILABLE");
    }
    W_CHECK(TpmProbe::CatalogToJson().find("BSD-3-Clause") != std::string::npos);

    // Valid TPM2_GetCapability command header (10-byte minimal frame: tag=0x8001, size=10, code=0x0000017A)
    const uint8_t validTpmCmd[10] = {0x80, 0x01, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x7A};
    auto tpmHdrOk = TpmProbe::ParseAndValidateCommandHeader(validTpmCmd, sizeof(validTpmCmd));
    W_CHECK(tpmHdrOk.valid);
    W_CHECK(tpmHdrOk.tag == 0x8001u);
    W_CHECK(tpmHdrOk.commandSize == 10u);
    W_CHECK(tpmHdrOk.commandCode == 0x17Au);

    // Reject bad tag & truncated frame
    const uint8_t badTagCmd[10] = {0x00, 0xC1, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x7A};
    W_CHECK(!TpmProbe::ParseAndValidateCommandHeader(badTagCmd, sizeof(badTagCmd)).valid);
    W_CHECK(!TpmProbe::ParseAndValidateCommandHeader(validTpmCmd, 6).valid);

    // UnavailableSwtpmBackend honesty
    UnavailableSwtpmBackend swtpm("/tmp/nonexistent_swtpm.sock");
    W_CHECK(!swtpm.IsImplemented());
    W_CHECK(swtpm.Start("/tmp").code == ErrorCode::NOT_IMPLEMENTED);
    std::vector<uint8_t> cmdVec(validTpmCmd, validTpmCmd + sizeof(validTpmCmd));
    W_CHECK(swtpm.SendCommand(cmdVec).Error().code == ErrorCode::NOT_IMPLEMENTED);

    return wtest::Summary("test_uefi_tpm_preflight");
}
