#pragma once

#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace voxrelay {

enum class LogLevel {
    Debug = 0,
    Info = 1,
    Warning = 2,
    Error = 3
};

class Logger {
public:
    static Logger& Instance();

    void Configure(const std::string& levelStr, const std::string& logFilePath = "");
    void Log(LogLevel level, const std::string& component, const std::string& message);

    void Debug(const std::string& component, const std::string& message);
    void Info(const std::string& component, const std::string& message);
    void Warning(const std::string& component, const std::string& message);
    void Error(const std::string& component, const std::string& message);

    std::vector<std::string> RecentLogs(size_t maxCount = 200);

private:
    Logger() = default;
    LogLevel minLevel_ = LogLevel::Info;
    std::mutex mutex_;
    std::ofstream file_;
    std::deque<std::string> ringBuffer_;
    static constexpr size_t kMaxRingEntries = 500;
};

}
