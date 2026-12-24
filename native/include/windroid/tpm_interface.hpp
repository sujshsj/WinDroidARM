#pragma once

#include <cstdint>
#include <string>

namespace windroid {

struct TpmProbeResult {
    bool hasDevTpm0 = false;
    int32_t devTpm0Errno = 0;
    bool hasDevTpmRm0 = false;
    int32_t devTpmRm0Errno = 0;
    std::string swtpmSocketPath;
    bool hasSwtpmSocket = false;
    int32_t swtpmErrno = 0;
    bool accessibleTpmAvailable = false;
    std::string summary;
};

// Probes legitimate TPM 2.0 device nodes and optional user-provided swtpm Unix socket.
// Never bypasses Windows 11 TPM 2.0 requirements.
class TpmProbe {
public:
    static TpmProbeResult Probe(const std::string& swtpmSocketPath = "");
    static std::string ToJson(const TpmProbeResult& res);
};

} // namespace windroid
