#include "windroid/types.hpp"

namespace windroid {

const char* ToString(CapabilityStatus status) {
    switch (status) {
        case CapabilityStatus::UNKNOWN: return "UNKNOWN";
        case CapabilityStatus::DETECTED: return "DETECTED";
        case CapabilityStatus::HARDWARE_CAPABLE: return "HARDWARE_CAPABLE";
        case CapabilityStatus::BACKEND_ACCESSIBLE: return "BACKEND_ACCESSIBLE";
        case CapabilityStatus::VM_BOOT_TESTED: return "VM_BOOT_TESTED";
        case CapabilityStatus::WINDOWS_BOOT_TESTED: return "WINDOWS_BOOT_TESTED";
        case CapabilityStatus::GPU_ACCELERATION_TESTED: return "GPU_ACCELERATION_TESTED";
    }
    return "UNKNOWN";
}

const char* ToString(BackendType type) {
    switch (type) {
        case BackendType::NONE: return "NONE";
        case BackendType::AVF_PKVM: return "AVF_PKVM";
        case BackendType::QUALCOMM_GUNYAH: return "QUALCOMM_GUNYAH";
        case BackendType::MEDIATEK_GENIEZONE: return "MEDIATEK_GENIEZONE";
        case BackendType::DIRECT_KVM: return "DIRECT_KVM";
        case BackendType::USERSPACE_ARM64: return "USERSPACE_ARM64";
    }
    return "NONE";
}

const char* ToString(BackendAvailability availability) {
    switch (availability) {
        case BackendAvailability::NOT_AVAILABLE: return "NOT_AVAILABLE";
        case BackendAvailability::NOT_IMPLEMENTED: return "NOT_IMPLEMENTED";
        case BackendAvailability::HARDWARE_ONLY_NO_PERMISSION: return "HARDWARE_ONLY_NO_PERMISSION";
        case BackendAvailability::MISSING_PREREQUISITES: return "MISSING_PREREQUISITES";
        case BackendAvailability::AVAILABLE: return "AVAILABLE";
    }
    return "NOT_AVAILABLE";
}

const char* ToString(SessionState state) {
    switch (state) {
        case SessionState::IDLE: return "IDLE";
        case SessionState::INITIALIZING: return "INITIALIZING";
        case SessionState::ACTIVE: return "ACTIVE";
        case SessionState::PAUSED: return "PAUSED";
        case SessionState::STOPPING: return "STOPPING";
        case SessionState::ERROR: return "ERROR";
        case SessionState::STOPPED: return "STOPPED";
    }
    return "IDLE";
}

const char* ToString(VmState state) {
    switch (state) {
        case VmState::STOPPED: return "STOPPED";
        case VmState::CONFIGURED: return "CONFIGURED";
        case VmState::STARTING: return "STARTING";
        case VmState::RUNNING: return "RUNNING";
        case VmState::PAUSED: return "PAUSED";
        case VmState::STOPPING: return "STOPPING";
        case VmState::ERROR: return "ERROR";
        case VmState::UNAVAILABLE: return "UNAVAILABLE";
    }
    return "UNAVAILABLE";
}

const char* ToString(ErrorCode code) {
    switch (code) {
        case ErrorCode::OK: return "OK";
        case ErrorCode::INVALID_ARGUMENT: return "INVALID_ARGUMENT";
        case ErrorCode::NOT_INITIALIZED: return "NOT_INITIALIZED";
        case ErrorCode::ALREADY_INITIALIZED: return "ALREADY_INITIALIZED";
        case ErrorCode::NOT_AVAILABLE: return "NOT_AVAILABLE";
        case ErrorCode::NOT_IMPLEMENTED: return "NOT_IMPLEMENTED";
        case ErrorCode::PERMISSION_DENIED: return "PERMISSION_DENIED";
        case ErrorCode::OUT_OF_MEMORY: return "OUT_OF_MEMORY";
        case ErrorCode::STORAGE_INSUFFICIENT: return "STORAGE_INSUFFICIENT";
        case ErrorCode::VULKAN_ERROR: return "VULKAN_ERROR";
        case ErrorCode::INVALID_STATE: return "INVALID_STATE";
        case ErrorCode::IO_ERROR: return "IO_ERROR";
        case ErrorCode::CHECKSUM_MISMATCH: return "CHECKSUM_MISMATCH";
        case ErrorCode::RECOVERY_EXHAUSTED: return "RECOVERY_EXHAUSTED";
        case ErrorCode::SECURITY_POLICY_BLOCKED: return "SECURITY_POLICY_BLOCKED";
    }
    return "UNKNOWN_ERROR";
}

} // namespace windroid
