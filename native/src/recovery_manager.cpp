#include "windroid/recovery_manager.hpp"

#include <algorithm>
#include <chrono>

namespace windroid {
namespace {

int64_t RecoveryNowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

} // namespace

RecoveryManager::RecoveryManager(RecoveryPolicy policy) : policy_(policy) {}

RecoveryManager::ComponentState& RecoveryManager::GetOrCreateLocked(const std::string& component) {
    for (auto& kv : states_) {
        if (kv.first == component) return kv.second;
    }
    states_.emplace_back(component, ComponentState{});
    return states_.back().second;
}

RecoveryDecision RecoveryManager::RecordFailure(
    const std::string& component,
    const ErrorInfo& error,
    int64_t nowMs) {
    const int64_t ts = nowMs > 0 ? nowMs : RecoveryNowMs();
    std::lock_guard<std::mutex> lock(mutex_);
    auto& st = GetOrCreateLocked(component);

    // Non-retryable policy/capability errors immediately stop retries.
    if (error.code == ErrorCode::NOT_AVAILABLE ||
        error.code == ErrorCode::NOT_IMPLEMENTED ||
        error.code == ErrorCode::PERMISSION_DENIED ||
        error.code == ErrorCode::SECURITY_POLICY_BLOCKED ||
        error.code == ErrorCode::INVALID_ARGUMENT ||
        error.code == ErrorCode::CHECKSUM_MISMATCH) {
        st.breakerOpen = true;
        return RecoveryDecision{
            false,
            st.consecutiveFailures,
            0,
            true,
            std::string("Non-retryable error: ") + ToString(error.code)};
    }

    if (st.windowStartMs == 0 || (ts - st.windowStartMs) > static_cast<int64_t>(policy_.breakerWindowMs)) {
        st.windowStartMs = ts;
        st.consecutiveFailures = 0;
        st.breakerOpen = false;
    }

    ++st.consecutiveFailures;
    if (st.consecutiveFailures > policy_.maxRetries) {
        st.breakerOpen = true;
        return RecoveryDecision{
            false,
            st.consecutiveFailures,
            0,
            true,
            "Retry budget exhausted; circuit breaker opened"};
    }

    uint32_t shift = st.consecutiveFailures > 0 ? (st.consecutiveFailures - 1) : 0;
    if (shift > 10) shift = 10;
    uint64_t delay = static_cast<uint64_t>(policy_.baseBackoffMs) << shift;
    if (delay > policy_.maxBackoffMs) delay = policy_.maxBackoffMs;

    return RecoveryDecision{
        true,
        st.consecutiveFailures,
        static_cast<uint32_t>(delay),
        false,
        "Bounded retry scheduled"};
}

void RecoveryManager::RecordSuccess(const std::string& component) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& st = GetOrCreateLocked(component);
    st.consecutiveFailures = 0;
    st.windowStartMs = 0;
    st.breakerOpen = false;
}

void RecoveryManager::Reset(const std::string& component) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (component.empty()) {
        states_.clear();
        return;
    }
    states_.erase(
        std::remove_if(states_.begin(), states_.end(), [&](const auto& kv) { return kv.first == component; }),
        states_.end());
}

uint32_t RecoveryManager::FailureCount(const std::string& component) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& kv : states_) {
        if (kv.first == component) return kv.second.consecutiveFailures;
    }
    return 0;
}

bool RecoveryManager::IsCircuitOpen(const std::string& component) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& kv : states_) {
        if (kv.first == component) return kv.second.breakerOpen;
    }
    return false;
}

} // namespace windroid
