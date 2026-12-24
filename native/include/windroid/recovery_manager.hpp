#pragma once

#include "windroid/types.hpp"

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace windroid {

struct RecoveryPolicy {
    uint32_t maxRetries = 3;
    uint32_t baseBackoffMs = 250;
    uint32_t maxBackoffMs = 4000;
    uint32_t breakerWindowMs = 60000;
};

struct RecoveryDecision {
    bool shouldRetry = false;
    uint32_t attemptNumber = 0;
    uint32_t recommendedDelayMs = 0;
    bool circuitBreakerOpen = false;
    std::string reason;
};

// Bounded recovery policy: prevents endless retry loops on graphics or VM failures.
class RecoveryManager {
public:
    explicit RecoveryManager(RecoveryPolicy policy = {});

    RecoveryDecision RecordFailure(const std::string& component, const ErrorInfo& error, int64_t nowMs = 0);
    void RecordSuccess(const std::string& component);
    void Reset(const std::string& component = "");

    uint32_t FailureCount(const std::string& component) const;
    bool IsCircuitOpen(const std::string& component) const;
    const RecoveryPolicy& Policy() const { return policy_; }

private:
    RecoveryPolicy policy_;
    mutable std::mutex mutex_;
    struct ComponentState {
        uint32_t consecutiveFailures = 0;
        int64_t windowStartMs = 0;
        bool breakerOpen = false;
    };
    std::vector<std::pair<std::string, ComponentState>> states_;
    ComponentState& GetOrCreateLocked(const std::string& component);
};

} // namespace windroid
