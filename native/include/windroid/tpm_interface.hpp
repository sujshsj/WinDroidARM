#pragma once

#include "windroid/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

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

struct SoftwareTpmSpec {
    std::string id;
    std::string name;
    std::string license;
    std::string sourceUrl;
    bool tpm20Spec = false;
    bool supportsPersistentState = false;
    bool usableOnStockAndroidApk = false;
    std::string status; // Strictly "NOT_IMPLEMENTED" or "NOT_AVAILABLE" on stock Android
    std::string notes;
};

struct Tpm2CommandHeader {
    uint16_t tag = 0;          // TPM_ST_NO_SESSIONS (0x8001) or TPM_ST_SESSIONS (0x8002)
    uint32_t commandSize = 0;  // Must be >= 10 and <= 4096 bytes for standard commands
    uint32_t commandCode = 0;
    bool valid = false;
    std::string error;
};

// Modular TPM 2.0 backend contract for a future supported VMM (e.g., AVF/crosvm vTPM).
// Never fakes TPM responses or bypasses Windows 11 TPM 2.0 requirements.
class ITpmBackend {
public:
    virtual ~ITpmBackend() = default;
    virtual std::string Id() const = 0;
    virtual std::string Name() const = 0;
    virtual std::string License() const = 0;
    virtual bool IsImplemented() const = 0;
    virtual TpmProbeResult Probe() const = 0;
    virtual ErrorInfo Start(const std::string& stateDir) = 0;
    virtual ErrorInfo Stop() = 0;
    virtual Result<std::vector<uint8_t>> SendCommand(const std::vector<uint8_t>& command) = 0;
};

class UnavailableSwtpmBackend final : public ITpmBackend {
public:
    explicit UnavailableSwtpmBackend(std::string socketPath = "") : socketPath_(std::move(socketPath)) {}
    std::string Id() const override { return "swtpm-libtpms"; }
    std::string Name() const override { return "swtpm + libtpms (BSD-3-Clause)"; }
    std::string License() const override { return "BSD-3-Clause"; }
    bool IsImplemented() const override { return false; }
    TpmProbeResult Probe() const override;
    ErrorInfo Start(const std::string& stateDir) override;
    ErrorInfo Stop() override;
    Result<std::vector<uint8_t>> SendCommand(const std::vector<uint8_t>& command) override;

private:
    std::string socketPath_;
};

// Probes legitimate TPM 2.0 device nodes and optional user-provided swtpm Unix socket.
// Never bypasses Windows 11 TPM 2.0 requirements.
class TpmProbe {
public:
    static constexpr uint16_t kTpmStNoSessions = 0x8001u;
    static constexpr uint16_t kTpmStSessions = 0x8002u;
    static constexpr uint32_t kMinCommandBytes = 10u;
    static constexpr uint32_t kMaxCommandBytes = 4096u;

    static TpmProbeResult Probe(const std::string& swtpmSocketPath = "");
    static Tpm2CommandHeader ParseAndValidateCommandHeader(const uint8_t* data, size_t size);
    static std::vector<SoftwareTpmSpec> GetSoftwareTpmCatalog();
    static std::string CatalogToJson();
    static std::string ToJson(const TpmProbeResult& res);
};

} // namespace windroid
