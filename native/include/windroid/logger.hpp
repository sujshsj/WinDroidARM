#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace windroid {

enum class LogLevel : int32_t {
    DEBUG = 0,
    INFO = 1,
    WARN = 2,
    ERROR = 3,
};

struct LogEntry {
    int64_t timestampMs = 0;
    LogLevel level = LogLevel::INFO;
    std::string tag;
    std::string message;
};

class Logger {
public:
    static Logger& Instance();

    void Log(LogLevel level, const std::string& tag, const std::string& message);
    void Debug(const std::string& tag, const std::string& message);
    void Info(const std::string& tag, const std::string& message);
    void Warn(const std::string& tag, const std::string& message);
    void Error(const std::string& tag, const std::string& message);

    std::vector<LogEntry> Snapshot(size_t maxEntries = 200) const;
    std::string FormatRecentAsText(size_t maxEntries = 200) const;
    void Clear();
    void SetCapacity(size_t maxEntries);

private:
    Logger() = default;
    mutable std::mutex mutex_;
    std::deque<LogEntry> entries_;
    size_t capacity_ = 500;
};

} // namespace windroid
