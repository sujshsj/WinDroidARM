#include "test_framework.hpp"
#include "windroid/vm_backends.hpp"

int main() {
    using namespace windroid;

    HardwareInfo armHw;
    armHw.isArm64 = true;
    armHw.cpuArchitecture = "arm64-v8a";
    armHw.totalRamBytes = 12ULL * 1024ULL * 1024ULL * 1024ULL;
    armHw.avfApexPresent = true;
    armHw.avfManagePermission = false;
    armHw.hasDevGunyah = true;
    armHw.devGunyahErrno = 13; // EACCES

    VmConfig validCfg;
    validCfg.vcpuCount = 2;
    validCfg.memoryMb = 4096;
    validCfg.diskSizeGb = 32;
    W_CHECK(ValidateVmConfig(validCfg, armHw).Ok());

    // Disallow Secure Boot bypass
    VmConfig noSb = validCfg;
    noSb.enableSecureBoot = false;
    W_CHECK(ValidateVmConfig(noSb, armHw).code == ErrorCode::SECURITY_POLICY_BLOCKED);

    // Disallow TPM 2.0 bypass
    VmConfig noTpm = validCfg;
    noTpm.enableTpm2 = false;
    W_CHECK(ValidateVmConfig(noTpm, armHw).code == ErrorCode::SECURITY_POLICY_BLOCKED);

    // Disallow experimental test-signed 3D drivers
    VmConfig exp3d = validCfg;
    exp3d.enableExperimental3d = true;
    W_CHECK(ValidateVmConfig(exp3d, armHw).code == ErrorCode::SECURITY_POLICY_BLOCKED);

    // Reject over-allocation of RAM (>75% host)
    VmConfig hugeRam = validCfg;
    hugeRam.memoryMb = 10240;
    W_CHECK(ValidateVmConfig(hugeRam, armHw).code == ErrorCode::OUT_OF_MEMORY);

    // BackendRegistry never falsely reports unready backends as AVAILABLE or running
    BackendRegistry reg;
    auto infos = reg.ProbeAll(armHw);
    W_CHECK(infos.size() == 5);
    for (const auto& info : infos) {
        W_CHECK(info.availability != BackendAvailability::AVAILABLE);
    }
    W_CHECK(reg.SelectBestBackend(armHw) == nullptr);

    // Stubs report NOT_AVAILABLE / NOT_IMPLEMENTED
    auto* avf = reg.FindBackend(BackendType::AVF_PKVM);
    W_CHECK(avf != nullptr);
    W_CHECK(!avf->Start().Ok());
    W_CHECK(avf->State() != VmState::RUNNING);

    auto* gunyah = reg.FindBackend(BackendType::QUALCOMM_GUNYAH);
    W_CHECK(gunyah != nullptr);
    W_CHECK(gunyah->Probe(armHw).availability == BackendAvailability::HARDWARE_ONLY_NO_PERMISSION);
    W_CHECK(gunyah->Start().code == ErrorCode::NOT_IMPLEMENTED);

    auto* userspace = reg.FindBackend(BackendType::USERSPACE_ARM64);
    W_CHECK(userspace != nullptr);
    W_CHECK(userspace->Probe(armHw).availability == BackendAvailability::NOT_IMPLEMENTED);

    // Modular VMM capability descriptors & NOT_IMPLEMENTED honesty
    const std::string capsJson = reg.DescribeAllCapabilitiesToJson(armHw);
    W_CHECK(capsJson.find("\"vmmStatus\":\"NOT_IMPLEMENTED\"") != std::string::npos);
    W_CHECK(BuildNotImplementedStatus("SampleVmm").code == ErrorCode::NOT_IMPLEMENTED);

    // Dynamic backend plugin registration check
    const size_t before = reg.BackendCount();
    reg.RegisterBackend(std::make_unique<UserspaceArm64Backend>());
    W_CHECK(reg.BackendCount() == before + 1);

    return wtest::Summary("test_vm_backends");
}
