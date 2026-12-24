#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace windroid {

enum class CapabilityStatus : int32_t {
    UNKNOWN = 0,
    DETECTED = 1,
    HARDWARE_CAPABLE = 2,
    BACKEND_ACCESSIBLE = 3,
    VM_BOOT_TESTED = 4,
    WINDOWS_BOOT_TESTED = 5,
    GPU_ACCELERATION_TESTED = 6,
};

const char* ToString(CapabilityStatus status);

enum class BackendType : int32_t {
    NONE = 0,
    AVF_PKVM = 1,
    QUALCOMM_GUNYAH = 2,
    MEDIATEK_GENIEZONE = 3,
    DIRECT_KVM = 4,
    USERSPACE_ARM64 = 5,
};

const char* ToString(BackendType type);

enum class BackendAvailability : int32_t {
    NOT_AVAILABLE = 0,
    NOT_IMPLEMENTED = 1,
    HARDWARE_ONLY_NO_PERMISSION = 2,
    MISSING_PREREQUISITES = 3,
    AVAILABLE = 4,
};

const char* ToString(BackendAvailability availability);

enum class SessionState : int32_t {
    IDLE = 0,
    INITIALIZING = 1,
    ACTIVE = 2,
    PAUSED = 3,
    STOPPING = 4,
    ERROR = 5,
    STOPPED = 6,
};

const char* ToString(SessionState state);

enum class VmState : int32_t {
    STOPPED = 0,
    CONFIGURED = 1,
    STARTING = 2,
    RUNNING = 3,
    PAUSED = 4,
    STOPPING = 5,
    ERROR = 6,
    UNAVAILABLE = 7,
};

const char* ToString(VmState state);

enum class ErrorCode : int32_t {
    OK = 0,
    INVALID_ARGUMENT = 1,
    NOT_INITIALIZED = 2,
    ALREADY_INITIALIZED = 3,
    NOT_AVAILABLE = 4,
    NOT_IMPLEMENTED = 5,
    PERMISSION_DENIED = 6,
    OUT_OF_MEMORY = 7,
    STORAGE_INSUFFICIENT = 8,
    VULKAN_ERROR = 9,
    INVALID_STATE = 10,
    IO_ERROR = 11,
    CHECKSUM_MISMATCH = 12,
    RECOVERY_EXHAUSTED = 13,
    SECURITY_POLICY_BLOCKED = 14,
};

const char* ToString(ErrorCode code);

struct ErrorInfo {
    ErrorCode code = ErrorCode::OK;
    std::string message;
    std::string detail;

    bool Ok() const { return code == ErrorCode::OK; }
    static ErrorInfo Success() { return {}; }
    static ErrorInfo Make(ErrorCode c, std::string msg, std::string det = {}) {
        return ErrorInfo{c, std::move(msg), std::move(det)};
    }
};

template <typename T>
class Result {
public:
    static Result Ok(T value) { return Result(std::move(value)); }
    static Result Err(ErrorCode code, std::string msg, std::string det = {}) {
        return Result(ErrorInfo::Make(code, std::move(msg), std::move(det)));
    }
    static Result Err(ErrorInfo info) { return Result(std::move(info)); }

    bool HasValue() const { return std::holds_alternative<T>(data_); }
    explicit operator bool() const { return HasValue(); }

    const T& Value() const { return std::get<T>(data_); }
    T& Value() { return std::get<T>(data_); }
    const ErrorInfo& Error() const { return std::get<ErrorInfo>(data_); }

private:
    explicit Result(T value) : data_(std::move(value)) {}
    explicit Result(ErrorInfo error) : data_(std::move(error)) {}
    std::variant<T, ErrorInfo> data_;
};

} // namespace windroid
