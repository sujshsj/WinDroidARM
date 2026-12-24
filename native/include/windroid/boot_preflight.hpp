#pragma once

#include "windroid/compatibility_db.hpp"
#include "windroid/hardware_detector.hpp"
#include "windroid/iso_verifier.hpp"
#include "windroid/tpm_interface.hpp"
#include "windroid/uefi_manager.hpp"
#include "windroid/virtual_disk.hpp"
#include "windroid/vm_backend.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace windroid {

enum class GateStatus : int32_t {
    PASS = 0,
    WARN = 1,
    FAIL = 2,
    BLOCKED = 3,
    NOT_CONFIGURED = 4,
};

const char* ToString(GateStatus status);

struct PreflightGate {
    std::string id;
    std::string title;
    GateStatus status = GateStatus::NOT_CONFIGURED;
    std::string evidence;
    std::string remediation;
};

struct BootPreflightInput {
    VmConfig vmConfig;
    std::string uefiCodePath;
    std::string uefiVarsPath;
    std::string swtpmSocketPath;
    bool computeIsoSha256 = false;
};

struct BootPreflightReport {
    bool readyForRealBootTest = false;
    uint32_t passedCount = 0;
    uint32_t totalCount = 0;
    std::string overallVerdict; // READY_FOR_BOOT_TEST / BLOCKED_PLATFORM_OR_ASSETS
    std::string summary;
    std::vector<PreflightGate> gates;
    std::string avfConfigJson;
    std::string qemuDiagnosticCommand;
};

class BootPreflightChecker {
public:
    static BootPreflightReport Evaluate(
        const HardwareInfo& hw,
        const GpuInfo& gpu,
        const std::vector<VmBackendInfo>& backends,
        const BootPreflightInput& input);

    static std::string BuildAvfConfigJson(const BootPreflightInput& input);
    static std::string BuildQemuDiagnosticCommand(const BootPreflightInput& input);
    static std::string ToJson(const BootPreflightReport& report);
};

} // namespace windroid
