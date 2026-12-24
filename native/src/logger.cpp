#include "windroid/logger.hpp"

#include <chrono>
#include <sstream>

#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace windroid {
namespace {

int64_t NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

const char* LevelTag(LogLevel level) {
    switch (level) {
        case LogLevel::DEBUG: return "D";
        case LogLevel::INFO: return "I";
        case LogLevel::WARN: return "W";
        case LogLevel::ERROR: return "E";
    }
    return "I";
}

} // namespace

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

void Logger::Log(LogLevel level, const std::string& tag, const std::string& message) {
#ifdef __ANDROID__
    int prio = ANDROID_LOG_INFO;
    switch (level) {
        case LogLevel::DEBUG: prio = ANDROID_LOG_DEBUG; break;
        case LogLevel::INFO: prio = ANDROID_LOG_INFO; break;
        case LogLevel::WARN: prio = ANDROID_LOG_WARN; break;
        case LogLevel::ERROR: prio = ANDROID_LOG_ERROR; break;
    }
    __android_log_print(prio, ("WinDroid/" + tag).c_str(), "%s", message.c_str());
#endif
    std::lock_guard<std::mutex> lock(mutex_);
    if (entries_.size() >= capacity_ && capacity_ > 0) {
        entries_.pop_front();
    }
    if (capacity_ > 0) {
        entries_.push_back(LogEntry{NowMs(), level, tag, message});
    }
}

void Logger::Debug(const std::string& tag, const std::string& message) {
    Log(LogLevel::DEBUG, tag, message);
}

void Logger::Info(const std::string& tag, const std::string& message) {
    Log(LogLevel::INFO, tag, message);
}

void Logger::Warn(const std::string& tag, const std::string& message) {
    Log(LogLevel::WARN, tag, message);
}

void Logger::Error(const std::string& tag, const std::string& message) {
    Log(LogLevel::ERROR, tag, message);
}

std::vector<LogEntry> Logger::Snapshot(size_t maxEntries) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (entries_.empty() || maxEntries == 0) return {};
    size_t count = entries_.size() < maxEntries ? entries_.size() : maxEntries;
    auto start = entries_.end() - static_cast<std::ptrdiff_t>(count);
    return std::vector<LogEntry>(start, entries_.end());
}

std::string Logger::FormatRecentAsText(size_t maxEntries) const {
    auto snap = Snapshot(maxEntries);
    std::ostringstream oss;
    for (const auto& entry : snap) {
        oss << "[" << entry.timestampMs << "][" << LevelTag(entry.level) << "]["
            << entry.tag << "] " << entry.message << "\n";
    }
    return oss.str();
}

void Logger::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
}

void Logger::SetCapacity(size_t maxEntries) {
    std::lock_guard<std::mutex> lock(mutex_);
    capacity_ = maxEntries == 0 ? 1 : maxEntries;
    while (entries_.size() > capacity_) {
        entries_.pop_front();
    }
}

} // namespace windroid
