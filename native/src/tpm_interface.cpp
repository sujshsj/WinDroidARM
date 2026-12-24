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

} // namespace windroid
