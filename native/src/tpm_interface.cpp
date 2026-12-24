#include "windroid/tpm_interface.hpp"

#include "windroid/json_util.hpp"

#include <cerrno>
#include <cstring>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace windroid {

TpmProbeResult TpmProbe::Probe(const std::string& swtpmSocketPath) {
    TpmProbeResult res;
    res.swtpmSocketPath = swtpmSocketPath;

    struct stat st{};
    if (stat("/dev/tpm0", &st) == 0) {
        res.hasDevTpm0 = true;
        res.devTpm0Errno = (access("/dev/tpm0", R_OK | W_OK) == 0) ? 0 : errno;
    } else {
        res.devTpm0Errno = errno;
    }

    if (stat("/dev/tpmrm0", &st) == 0) {
        res.hasDevTpmRm0 = true;
        res.devTpmRm0Errno = (access("/dev/tpmrm0", R_OK | W_OK) == 0) ? 0 : errno;
    } else {
        res.devTpmRm0Errno = errno;
    }

    if (!swtpmSocketPath.empty()) {
        if (stat(swtpmSocketPath.c_str(), &st) == 0 && S_ISSOCK(st.st_mode)) {
            res.hasSwtpmSocket = true;
            res.swtpmErrno = (access(swtpmSocketPath.c_str(), R_OK | W_OK) == 0) ? 0 : errno;
        } else {
            res.swtpmErrno = (stat(swtpmSocketPath.c_str(), &st) == 0) ? ENOTSOCK : errno;
        }
    }

    res.accessibleTpmAvailable =
        (res.hasDevTpmRm0 && res.devTpmRm0Errno == 0) ||
        (res.hasDevTpm0 && res.devTpm0Errno == 0) ||
        (res.hasSwtpmSocket && res.swtpmErrno == 0);

    if (res.hasSwtpmSocket && res.swtpmErrno == 0) {
        res.summary = "Accessible swtpm TPM 2.0 Unix control socket detected.";
    } else if (res.hasDevTpmRm0 && res.devTpmRm0Errno == 0) {
        res.summary = "Accessible hardware TPM resource manager (/dev/tpmrm0) detected.";
    } else if (res.hasDevTpm0 && res.devTpm0Errno == 0) {
        res.summary = "Accessible hardware TPM device (/dev/tpm0) detected.";
    } else if (res.hasDevTpm0 || res.hasDevTpmRm0) {
        res.summary = "TPM device node present, but restricted by OS permissions/SELinux.";
    } else if (!swtpmSocketPath.empty()) {
        res.summary = "Configured swtpm socket unavailable (" + std::string(std::strerror(res.swtpmErrno)) + ").";
    } else {
        res.summary = "No accessible TPM 2.0 device or swtpm emulator socket found. Windows 11 TPM 2.0 requirement is NOT bypassed.";
    }
    return res;
}

std::string TpmProbe::ToJson(const TpmProbeResult& res) {
    std::ostringstream oss;
    oss << "{"
        << "\"hasDevTpm0\":" << (res.hasDevTpm0 ? "true" : "false") << ","
        << "\"devTpm0Errno\":" << res.devTpm0Errno << ","
        << "\"hasDevTpmRm0\":" << (res.hasDevTpmRm0 ? "true" : "false") << ","
        << "\"devTpmRm0Errno\":" << res.devTpmRm0Errno << ","
        << "\"swtpmSocketPath\":" << json::Quote(res.swtpmSocketPath) << ","
        << "\"hasSwtpmSocket\":" << (res.hasSwtpmSocket ? "true" : "false") << ","
        << "\"swtpmErrno\":" << res.swtpmErrno << ","
        << "\"accessibleTpmAvailable\":" << (res.accessibleTpmAvailable ? "true" : "false") << ","
        << "\"summary\":" << json::Quote(res.summary)
        << "}";
    return oss.str();
}

TpmProbeResult UnavailableSwtpmBackend::Probe() const {
    return TpmProbe::Probe(socketPath_);
}

ErrorInfo UnavailableSwtpmBackend::Start(const std::string&) {
    return ErrorInfo::Make(
        ErrorCode::NOT_IMPLEMENTED,
        "Software TPM 2.0 (swtpm/libtpms) daemon execution is NOT_IMPLEMENTED inside stock non-rooted Android APKs.");
}

ErrorInfo UnavailableSwtpmBackend::Stop() {
    return ErrorInfo::Success();
}

Result<std::vector<uint8_t>> UnavailableSwtpmBackend::SendCommand(const std::vector<uint8_t>& command) {
    auto hdr = TpmProbe::ParseAndValidateCommandHeader(command.data(), command.size());
    if (!hdr.valid) {
        return Result<std::vector<uint8_t>>::Err(ErrorCode::INVALID_ARGUMENT, hdr.error);
    }
    return Result<std::vector<uint8_t>>::Err(
        ErrorCode::NOT_IMPLEMENTED,
        "No live TPM 2.0 / swtpm backend is connected; command was validated only and never faked.");
}

Tpm2CommandHeader TpmProbe::ParseAndValidateCommandHeader(const uint8_t* data, size_t size) {
    Tpm2CommandHeader hdr;
    if (!data || size < kMinCommandBytes) {
        hdr.error = "TPM 2.0 command buffer shorter than 10-byte TCG header.";
        return hdr;
    }
    hdr.tag = static_cast<uint16_t>((static_cast<uint16_t>(data[0]) << 8) | data[1]);
    hdr.commandSize =
        (static_cast<uint32_t>(data[2]) << 24) |
        (static_cast<uint32_t>(data[3]) << 16) |
        (static_cast<uint32_t>(data[4]) << 8) |
        static_cast<uint32_t>(data[5]);
    hdr.commandCode =
        (static_cast<uint32_t>(data[6]) << 24) |
        (static_cast<uint32_t>(data[7]) << 16) |
        (static_cast<uint32_t>(data[8]) << 8) |
        static_cast<uint32_t>(data[9]);

    if (hdr.tag != kTpmStNoSessions && hdr.tag != kTpmStSessions) {
        hdr.error = "Invalid TPM 2.0 structure tag (expected 0x8001 or 0x8002).";
        return hdr;
    }
    if (hdr.commandSize < kMinCommandBytes || hdr.commandSize > kMaxCommandBytes) {
        hdr.error = "TPM 2.0 commandSize out of bounds (10..4096).";
        return hdr;
    }
    if (hdr.commandSize != size) {
        hdr.error = "TPM 2.0 commandSize does not match buffer length.";
        return hdr;
    }
    hdr.valid = true;
    return hdr;
}

std::vector<SoftwareTpmSpec> TpmProbe::GetSoftwareTpmCatalog() {
    return {
        {
            "libtpms",
            "IBM/stefanberger libtpms",
            "BSD-3-Clause",
            "https://github.com/stefanberger/libtpms",
            true,
            true,
            false,
            "NOT_IMPLEMENTED",
            "In-process C library implementing TPM 1.2/2.0 state machine; candidate for future supported AVF/crosvm host VMM integration."
        },
        {
            "swtpm",
            "stefanberger swtpm",
            "BSD-3-Clause",
            "https://github.com/stefanberger/swtpm",
            true,
            true,
            false,
            "NOT_IMPLEMENTED",
            "Unix-socket / chardev TPM 2.0 emulator built on libtpms. Requires a VMM that exposes an ACPI TPM2 CRB/TIS device to the guest."
        },
        {
            "ms-tpm-20-ref",
            "Microsoft TCG TPM 2.0 Reference Implementation",
            "BSD-3-Clause",
            "https://github.com/microsoft/ms-tpm-20-ref",
            true,
            true,
            false,
            "NOT_IMPLEMENTED",
            "Mirrored in AOSP (platform/external/ms-tpm-20-ref). Upstream notes OpenSSL 3 migration caveats; simulator only, not exposed to untrusted Android APKs."
        },
        {
            "android-keymint",
            "Android KeyMint / StrongBox",
            "Apache-2.0 (framework)",
            "https://source.android.com/docs/security/features/keystore",
            false,
            true,
            false,
            "NOT_AVAILABLE",
            "Host Android hardware keystore, not a TCG ACPI TPM 2.0 device; cannot satisfy Windows 11 guest TPM 2.0 without an OEM/AVF vTPM bridge."
        }
    };
}

std::string TpmProbe::CatalogToJson() {
    auto list = GetSoftwareTpmCatalog();
    std::ostringstream oss;
    oss << "[";
    for (size_t i = 0; i < list.size(); ++i) {
        if (i > 0) oss << ",";
        const auto& e = list[i];
        oss << "{"
            << "\"id\":" << json::Quote(e.id) << ","
            << "\"name\":" << json::Quote(e.name) << ","
            << "\"license\":" << json::Quote(e.license) << ","
            << "\"sourceUrl\":" << json::Quote(e.sourceUrl) << ","
            << "\"tpm20Spec\":" << (e.tpm20Spec ? "true" : "false") << ","
            << "\"supportsPersistentState\":" << (e.supportsPersistentState ? "true" : "false") << ","
            << "\"usableOnStockAndroidApk\":" << (e.usableOnStockAndroidApk ? "true" : "false") << ","
            << "\"status\":" << json::Quote(e.status) << ","
            << "\"notes\":" << json::Quote(e.notes)
            << "}";
    }
    oss << "]";
    return oss.str();
}

} // namespace windroid
