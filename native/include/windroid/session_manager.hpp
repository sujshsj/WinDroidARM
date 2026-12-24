#pragma once

#include "windroid/types.hpp"

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace windroid {

struct SessionEvent {
    int64_t timestampMs = 0;
    SessionState from = SessionState::IDLE;
    SessionState to = SessionState::IDLE;
    std::string reason;
};

class SessionManager {
public:
    using StateListener = std::function<void(const SessionEvent&)>;

    SessionManager() = default;

    SessionState State() const;
    ErrorInfo TransitionTo(SessionState next, const std::string& reason = "");
    void Reset(const std::string& reason = "reset");

    bool CanTransition(SessionState from, SessionState to) const;
    void SetListener(StateListener listener);

    uint64_t SessionId() const;
    std::string LastError() const;
    void RecordError(const std::string& message);
    std::vector<SessionEvent> History(size_t maxEntries = 50) const;

private:
    mutable std::mutex mutex_;
    SessionState state_ = SessionState::IDLE;
    uint64_t sessionId_ = 0;
    std::string lastError_;
    std::vector<SessionEvent> history_;
    StateListener listener_;
};

} // namespace windroid
