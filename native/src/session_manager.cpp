#include "windroid/session_manager.hpp"

#include "windroid/logger.hpp"

#include <chrono>

namespace windroid {
namespace {

int64_t SessionNowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

} // namespace

SessionState SessionManager::State() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

bool SessionManager::CanTransition(SessionState from, SessionState to) const {
    if (from == to) return true;
    switch (from) {
        case SessionState::IDLE:
            return to == SessionState::INITIALIZING || to == SessionState::ERROR;
        case SessionState::INITIALIZING:
            return to == SessionState::ACTIVE || to == SessionState::ERROR || to == SessionState::STOPPING || to == SessionState::STOPPED;
        case SessionState::ACTIVE:
            return to == SessionState::PAUSED || to == SessionState::STOPPING || to == SessionState::ERROR;
        case SessionState::PAUSED:
            return to == SessionState::ACTIVE || to == SessionState::STOPPING || to == SessionState::ERROR;
        case SessionState::STOPPING:
            return to == SessionState::STOPPED || to == SessionState::ERROR;
        case SessionState::ERROR:
            return to == SessionState::IDLE || to == SessionState::STOPPING || to == SessionState::STOPPED;
        case SessionState::STOPPED:
            return to == SessionState::IDLE || to == SessionState::INITIALIZING;
    }
    return false;
}

ErrorInfo SessionManager::TransitionTo(SessionState next, const std::string& reason) {
    StateListener listenerCopy;
    SessionEvent evt;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!CanTransition(state_, next)) {
            return ErrorInfo::Make(
                ErrorCode::INVALID_STATE,
                std::string("Invalid session transition from ") + ToString(state_) + " to " + ToString(next),
                reason);
        }
        evt = SessionEvent{SessionNowMs(), state_, next, reason};
        if (next == SessionState::INITIALIZING && (state_ == SessionState::IDLE || state_ == SessionState::STOPPED)) {
            ++sessionId_;
            lastError_.clear();
        }
        if (next == SessionState::ERROR && !reason.empty()) {
            lastError_ = reason;
        }
        state_ = next;
        if (history_.size() >= 200) {
            history_.erase(history_.begin());
        }
        history_.push_back(evt);
        listenerCopy = listener_;
    }

    Logger::Instance().Info(
        "SessionManager",
        std::string(ToString(evt.from)) + " -> " + ToString(evt.to) + (reason.empty() ? "" : (": " + reason)));

    if (listenerCopy) {
        listenerCopy(evt);
    }
    return ErrorInfo::Success();
}

void SessionManager::Reset(const std::string& reason) {
    std::lock_guard<std::mutex> lock(mutex_);
    SessionEvent evt{SessionNowMs(), state_, SessionState::IDLE, reason};
    state_ = SessionState::IDLE;
    lastError_.clear();
    history_.push_back(evt);
}

void SessionManager::SetListener(StateListener listener) {
    std::lock_guard<std::mutex> lock(mutex_);
    listener_ = std::move(listener);
}

uint64_t SessionManager::SessionId() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sessionId_;
}

std::string SessionManager::LastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastError_;
}

void SessionManager::RecordError(const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    lastError_ = message;
}

std::vector<SessionEvent> SessionManager::History(size_t maxEntries) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (history_.empty() || maxEntries == 0) return {};
    size_t count = history_.size() < maxEntries ? history_.size() : maxEntries;
    return std::vector<SessionEvent>(history_.end() - static_cast<std::ptrdiff_t>(count), history_.end());
}

} // namespace windroid
