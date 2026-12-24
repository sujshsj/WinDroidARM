#include "windroid/boot_preflight.hpp"

#include "windroid/json_util.hpp"

#include <sstream>

namespace windroid {
namespace {

constexpr uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;

std::string ShellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

} // namespace

const char* ToString(GateStatus status) {
    switch (status) {
        case GateStatus::PASS: return "PASS";
        case GateStatus::WARN: return "WARN";
        case GateStatus::FAIL: return "FAIL";
        case GateStatus::BLOCKED: return "BLOCKED";
        case GateStatus::NOT_CONFIGURED: return "NOT_CONFIGURED";
    }
    return "NOT_CONFIGURED";
}

std::string BootPreflightChecker::BuildAvfConfigJson(const BootPreflightInput& input) {
    std::ostringstream oss;
    oss << "{\n"
        << "  \"name\": " << json::Quote(input.vmConfig.vmName) << ",\n"
        << "  \"cpu_topology\": \"match_host\",\n"
        << "  \"num_vcpus\": " << input.vmConfig.vcpuCount << ",\n"
        << "  \"memory_mib\": " << input.vmConfig.memoryMb << ",\n"
        << "  \"platform_version\": \"~1.0\",\n"
        << "  \"protected\": false,\n"
        << "  \"bootloader\": " << json::Quote(input.uefiCodePath.empty() ? "<USER_SUPPLIED_AAVMF_CODE.fd>" : input.uefiCodePath) << ",\n"
        << "  \"disks\": [\n"
        << "    { \"image\": " << json::Quote(input.vmConfig.diskImagePath.empty() ? "<VIRTUAL_DISK.img>" : input.vmConfig.diskImagePath) << ", \"writable\": true }";
    if (!input.vmConfig.isoPath.empty()) {
        oss << ",\n    { \"image\": " << json::Quote(input.vmConfig.isoPath) << ", \"writable\": false }";
    }
    oss << "\n  ],\n"
        << "  \"network\": " << (input.vmConfig.enableNetworking ? "true" : "false") << ",\n"
        << "  \"gpu\": { \"backend\": \"2d\", \"width\": " << input.vmConfig.displayWidth << ", \"height\": " << input.vmConfig.displayHeight << " },\n"
        << "  \"windroid_notes\": \"Requires AVF @SystemApi permissions (MANAGE_VIRTUAL_MACHINE, USE_CUSTOM_VIRTUAL_MACHINE), ARM64 UEFI Secure Boot firmware, and TPM 2.0 device profile.\"\n"
        << "}";
    return oss.str();
}

std::string BootPreflightChecker::BuildQemuDiagnosticCommand(const BootPreflightInput& input) {
    const std::string code = input.uefiCodePath.empty() ? "<AAVMF_CODE.ms.fd>" : input.uefiCodePath;
    const std::string vars = input.uefiVarsPath.empty() ? "<AAVMF_VARS.ms.fd>" : input.uefiVarsPath;
    const std::string disk = input.vmConfig.diskImagePath.empty() ? "<win11_disk.img>" : input.vmConfig.diskImagePath;
    const std::string iso = input.vmConfig.isoPath.empty() ? "<Win11_ARM64_Official.iso>" : input.vmConfig.isoPath;
    const std::string tpmSock = input.swtpmSocketPath.empty() ? "/tmp/swtpm-sock" : input.swtpmSocketPath;

    std::ostringstream oss;
    oss << "qemu-system-aarch64 \\\n"
        << "  -machine virt,gic-version=3 \\\n"
        << "  -accel kvm -cpu host \\\n"
        << "  -smp " << input.vmConfig.vcpuCount << " \\\n"
        << "  -m " << input.vmConfig.memoryMb << "M \\\n"
        << "  -drive if=pflash,format=raw,readonly=on,file=" << ShellQuote(code) << " \\\n"
        << "  -drive if=pflash,format=raw,file=" << ShellQuote(vars) << " \\\n"
        << "  -chardev socket,id=chrtpm,path=" << ShellQuote(tpmSock) << " \\\n"
        << "  -tpmdev emulator,id=tpm0,chardev=chrtpm \\\n"
        << "  -device tpm-tis-device,tpmdev=tpm0 \\\n"
        << "  -device virtio-gpu-pci,xres=" << input.vmConfig.displayWidth << ",yres=" << input.vmConfig.displayHeight << " \\\n"
        << "  -device qemu-xhci -device usb-kbd -device usb-tablet \\\n"
        << "  -drive if=virtio,format=raw,file=" << ShellQuote(disk) << " \\\n"
        << "  -cdrom " << ShellQuote(iso);
    if (input.vmConfig.enableNetworking) {
        oss << " \\\n  -netdev user,id=net0 -device virtio-net-pci,netdev=net0,romfile=";
    }
    return oss.str();
}

BootPreflightReport BootPreflightChecker::Evaluate(
    const HardwareInfo& hw,
    const GpuInfo& gpu,
    const std::vector<VmBackendInfo>& backends,
    const BootPreflightInput& input) {
    BootPreflightReport report;
    auto addGate = [&](const std::string& id, const std::string& title, GateStatus st,
                       const std::string& evidence, const std::string& remediation) {
        report.gates.push_back(PreflightGate{id, title, st, evidence, remediation});
    };

    // 1. Host Architecture
    addGate(
        "host_arch",
        "ARM64 Host Architecture",
        hw.isArm64 ? GateStatus::PASS : GateStatus::FAIL,
        "arch=" + hw.cpuArchitecture + ", soc=" + hw.socName + ", cores=" + std::to_string(hw.cpuCoreCount),
        hw.isArm64 ? "" : "Native Windows 11 ARM64 virtualization requires an ARM64 Android host.");

    // 2. Host RAM
    const uint64_t ramGib = hw.totalRamBytes / kGiB;
    if (hw.totalRamBytes >= 8ULL * kGiB) {
        addGate("host_ram", "Host RAM (>= 6 GiB min / 8 GiB rec)", GateStatus::PASS,
                std::to_string(ramGib) + " GiB total", "");
    } else if (hw.totalRamBytes >= 6ULL * kGiB) {
        addGate("host_ram", "Host RAM (>= 6 GiB min / 8 GiB rec)", GateStatus::WARN,
                std::to_string(ramGib) + " GiB total (meets minimum, below 8 GiB recommended)",
                "Close background apps before attempting VM launch.");
    } else {
        addGate("host_ram", "Host RAM (>= 6 GiB min / 8 GiB rec)", GateStatus::FAIL,
                std::to_string(ramGib) + " GiB total",
                "Genuine Windows 11 ARM64 VM requires at least 6 GiB host RAM.");
    }

    // 3. Free Storage
    const uint64_t freeGib = hw.availableStorageBytes / kGiB;
    addGate(
        "storage",
        "Free Storage (>= 24 GiB)",
        hw.availableStorageBytes >= 24ULL * kGiB ? GateStatus::PASS : GateStatus::FAIL,
        std::to_string(freeGib) + " GiB available",
        hw.availableStorageBytes >= 24ULL * kGiB ? "" : "Free at least 24 GiB for official ISO + virtual disk + overhead.");

    // 4. Host Graphics (M0 Vulkan)
    if (gpu.vulkanSupported && gpu.hasGraphicsQueue && gpu.hasSwapchainExtension) {
        addGate("host_vulkan", "Host Vulkan Display (M0)", GateStatus::PASS,
                gpu.deviceName + " (API " + std::to_string(gpu.deviceApiVersion >> 22) + "." +
                std::to_string((gpu.deviceApiVersion >> 12) & 0x3FFu) + "." +
                std::to_string(gpu.deviceApiVersion & 0xFFFu) + ")",
                "");
    } else {
        addGate("host_vulkan", "Host Vulkan Display (M0)", GateStatus::FAIL,
                gpu.errorDetail.empty() ? "Vulkan swapchain/graphics queue unavailable" : gpu.errorDetail,
                "Device must expose Vulkan with graphics queue and VK_KHR_swapchain.");
    }

    // 5. Virtualization Hypervisor Backend
    const VmBackendInfo* usable = nullptr;
    for (const auto& b : backends) {
        if (b.availability == BackendAvailability::AVAILABLE) {
            usable = &b;
            break;
        }
    }
    if (usable) {
        addGate("hypervisor", "Accessible ARM64 Hypervisor Backend", GateStatus::PASS,
                usable->name + " (" + ToString(usable->availability) + ")", "");
    } else {
        addGate("hypervisor", "Accessible ARM64 Hypervisor Backend", GateStatus::BLOCKED,
                "No runtime-accessible hypervisor backend available to this normal APK.",
                "Stock Android blocks /dev/{kvm,gunyah,gzvm} via SELinux and restricts AVF @SystemApi permissions.");
    }

    // 6. Official Windows 11 ARM64 ISO
    if (input.vmConfig.isoPath.empty()) {
        addGate("windows_iso", "Windows 11 ARM64 ISO", GateStatus::NOT_CONFIGURED,
                "No ISO imported or downloaded yet.",
                "Use 'Download Official ISO' (in-app Microsoft portal) or 'Import Windows ISO'.");
    } else {
        auto isoRes = IsoVerifier::InspectIsoFile(input.vmConfig.isoPath, input.computeIsoSha256);
        if (!isoRes) {
            addGate("windows_iso", "Windows 11 ARM64 ISO", GateStatus::FAIL,
                    isoRes.Error().message, "Re-import or resume the official Windows 11 ARM64 ISO.");
        } else if (isoRes.Value().likelyBootableWindowsMedia) {
            addGate("windows_iso", "Windows 11 ARM64 ISO", GateStatus::PASS,
                    isoRes.Value().volumeId + " (" + std::to_string(isoRes.Value().fileSizeBytes / (1024ULL * 1024ULL)) + " MiB)",
                    "Verify SHA-256 against Microsoft's published value.");
        } else {
            addGate("windows_iso", "Windows 11 ARM64 ISO", GateStatus::WARN,
                    isoRes.Value().note,
                    "Confirm the selected image is an official unmodified Windows 11 ARM64 ISO.");
        }
    }

    // 7. Virtual Disk (GPT + ESP or QCOW2)
    if (input.vmConfig.diskImagePath.empty()) {
        addGate("virtual_disk", "Virtual Disk Image (>= 20 GiB GPT)", GateStatus::NOT_CONFIGURED,
                "No virtual disk image created yet.",
                "Tap 'Create GPT Disk' in the Boot Pre-Flight panel to create a sparse 32 GiB GPT image.");
    } else {
        auto diskRes = VirtualDiskManager::InspectDisk(input.vmConfig.diskImagePath);
        if (!diskRes) {
            addGate("virtual_disk", "Virtual Disk Image (>= 20 GiB GPT)", GateStatus::FAIL,
                    diskRes.Error().message, "Recreate or re-import a valid virtual disk image.");
        } else {
            const auto& d = diskRes.Value();
            const bool okRaw = (d.format == DiskFormat::RAW && d.virtualSizeBytes >= 20ULL * kGiB &&
                                d.hasValidGptHeader && d.hasValidBackupGpt && d.hasValidPartitionCrc && d.hasEfiSystemPartition);
            const bool okQcow2 = (d.format == DiskFormat::QCOW2 && d.virtualSizeBytes >= 20ULL * kGiB);
            addGate("virtual_disk", "Virtual Disk Image (>= 20 GiB GPT)",
                    (okRaw || okQcow2) ? GateStatus::PASS : GateStatus::WARN,
                    std::string(ToString(d.format)) + " " + std::to_string(d.virtualSizeBytes / kGiB) + " GiB virtual (" +
                    std::to_string(d.allocatedBytes / (1024ULL * 1024ULL)) + " MiB allocated) - " + d.note,
                    (okRaw || okQcow2) ? "" : "Create a GPT-formatted disk with an EFI System Partition.");
        }
    }

    // 8. ARM64 UEFI Firmware (_FVH)
    if (input.uefiCodePath.empty()) {
        addGate("uefi_firmware", "ARM64 UEFI Firmware (_FVH)", GateStatus::NOT_CONFIGURED,
                "No legitimate ARM64 UEFI firmware (.fd) imported.",
                "Import EDK2 AAVMF_CODE.fd / QEMU_EFI.fd (WinDroid ARM never bundles proprietary firmware).");
    } else {
        auto fwRes = UefiFirmwareManager::InspectFirmwareFile(input.uefiCodePath, false);
        if (!fwRes) {
            addGate("uefi_firmware", "ARM64 UEFI Firmware (_FVH)", GateStatus::FAIL,
                    fwRes.Error().message, "Import a valid EDK2 ARM64 UEFI CODE firmware image.");
        } else {
            const auto& fw = fwRes.Value();
            const bool valid = fw.hasFirmwareVolumeHeader && fw.headerChecksumValid && fw.sizeWithinExpectedBounds;
            addGate("uefi_firmware", "ARM64 UEFI Firmware (_FVH)",
                    valid ? GateStatus::PASS : GateStatus::FAIL,
                    fw.note + " (" + std::to_string(fw.fileSizeBytes / 1024ULL) + " KiB)",
                    valid ? "" : "Provide an uncorrupted EDK2 AArch64 UEFI firmware volume.");
        }
    }

    // 9. Secure Boot Policy & NVRAM VARS
    if (!input.vmConfig.enableSecureBoot) {
        addGate("secure_boot", "Secure Boot Policy & NVRAM", GateStatus::FAIL,
                "Secure Boot disabled in config (blocked by project security policy).",
                "Re-enable Secure Boot; bypassing Windows 11 requirements is prohibited.");
    } else if (input.uefiVarsPath.empty()) {
        addGate("secure_boot", "Secure Boot Policy & NVRAM", GateStatus::NOT_CONFIGURED,
                "Policy ON, but no per-VM UEFI NVRAM VARS image configured.",
                "Import an official EDK2 Secure Boot VARS template (AAVMF_VARS.ms.fd).");
    } else {
        auto vRes = UefiFirmwareManager::InspectFirmwareFile(input.uefiVarsPath, false);
        const bool okVars = vRes.HasValue() && vRes.Value().hasFirmwareVolumeHeader && vRes.Value().headerChecksumValid;
        addGate("secure_boot", "Secure Boot Policy & NVRAM",
                okVars ? GateStatus::PASS : GateStatus::FAIL,
                okVars ? "Secure Boot ON + valid NVRAM VARS volume." : "Invalid or unreadable NVRAM VARS image.",
                okVars ? "" : "Provide a valid writable UEFI NVRAM VARS image.");
    }

    // 10. TPM 2.0 Device / swtpm Socket
    if (!input.vmConfig.enableTpm2) {
        addGate("tpm2", "TPM 2.0 Requirement", GateStatus::FAIL,
                "TPM 2.0 disabled in config (blocked by project security policy).",
                "Re-enable TPM 2.0; bypassing Windows 11 requirements is prohibited.");
    } else {
        auto tpm = TpmProbe::Probe(input.swtpmSocketPath);
        addGate("tpm2", "TPM 2.0 Requirement",
                tpm.accessibleTpmAvailable ? GateStatus::PASS : GateStatus::BLOCKED,
                tpm.summary,
                tpm.accessibleTpmAvailable ? "" : "Requires an accessible /dev/tpmrm0 or swtpm TPM 2.0 emulator socket inside a supported VMM.");
    }

    report.totalCount = static_cast<uint32_t>(report.gates.size());
    bool anyBlocking = false;
    for (const auto& g : report.gates) {
        if (g.status == GateStatus::PASS) {
            ++report.passedCount;
        } else if (g.status == GateStatus::FAIL || g.status == GateStatus::BLOCKED || g.status == GateStatus::NOT_CONFIGURED) {
            anyBlocking = true;
        }
    }

    report.readyForRealBootTest = !anyBlocking;
    report.overallVerdict = report.readyForRealBootTest
        ? "READY_FOR_BOOT_TEST"
        : "BLOCKED_PLATFORM_OR_ASSETS";
    report.summary = report.readyForRealBootTest
        ? ("All " + std::to_string(report.passedCount) + "/" + std::to_string(report.totalCount) +
           " genuine Windows 11 ARM64 boot prerequisites passed.")
        : (std::to_string(report.passedCount) + "/" + std::to_string(report.totalCount) +
           " boot gates passed. Genuine Windows 11 ARM64 cannot boot yet — resolve blocked/missing gates below.");
    report.avfConfigJson = BuildAvfConfigJson(input);
    report.qemuDiagnosticCommand = BuildQemuDiagnosticCommand(input);
    return report;
}

std::string BootPreflightChecker::ToJson(const BootPreflightReport& report) {
    std::ostringstream oss;
    oss << "{"
        << "\"readyForRealBootTest\":" << (report.readyForRealBootTest ? "true" : "false") << ","
        << "\"passedCount\":" << report.passedCount << ","
        << "\"totalCount\":" << report.totalCount << ","
        << "\"overallVerdict\":" << json::Quote(report.overallVerdict) << ","
        << "\"summary\":" << json::Quote(report.summary) << ","
        << "\"avfConfigJson\":" << json::Quote(report.avfConfigJson) << ","
        << "\"qemuDiagnosticCommand\":" << json::Quote(report.qemuDiagnosticCommand) << ","
        << "\"gates\":[";
    for (size_t i = 0; i < report.gates.size(); ++i) {
        if (i > 0) oss << ",";
        const auto& g = report.gates[i];
        oss << "{"
            << "\"id\":" << json::Quote(g.id) << ","
            << "\"title\":" << json::Quote(g.title) << ","
            << "\"status\":" << json::Quote(ToString(g.status)) << ","
            << "\"evidence\":" << json::Quote(g.evidence) << ","
            << "\"remediation\":" << json::Quote(g.remediation)
            << "}";
    }
    oss << "]}";
    return oss.str();
}

} // namespace windroid
