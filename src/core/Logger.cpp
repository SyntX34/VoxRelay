#include "core/Logger.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace voxrelay {

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

void Logger::Configure(const std::string& levelStr, const std::string& logFilePath) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string upper = levelStr;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });

    if (upper == "DEBUG") minLevel_ = LogLevel::Debug;
    else if (upper == "WARNING" || upper == "WARN") minLevel_ = LogLevel::Warning;
    else if (upper == "ERROR" || upper == "CRITICAL") minLevel_ = LogLevel::Error;
    else minLevel_ = LogLevel::Info;

    if (file_.is_open()) {
        file_.close();
    }
    if (!logFilePath.empty()) {
        file_.open(logFilePath, std::ios::out | std::ios::app);
    }
}

void Logger::Log(LogLevel level, const std::string& component, const std::string& message) {
    if (level < minLevel_) return;

    auto now = std::chrono::system_clock::now();
    std::time_t nowTime = std::chrono::system_clock::to_time_t(now);
    std::tm localTm{};
#ifdef _WIN32
    localtime_s(&localTm, &nowTime);
#else
    localtime_r(&nowTime, &localTm);
#endif

    const char* levelName = "INFO";
    switch (level) {
        case LogLevel::Debug:   levelName = "DEBUG"; break;
        case LogLevel::Info:    levelName = "INFO"; break;
        case LogLevel::Warning: levelName = "WARNING"; break;
        case LogLevel::Error:   levelName = "ERROR"; break;
    }

    std::ostringstream oss;
    oss << std::put_time(&localTm, "%Y-%m-%dT%H:%M:%S")
        << " | " << levelName
        << " | [" << component << "] " << message;
    std::string line = oss.str();

    std::lock_guard<std::mutex> lock(mutex_);
    std::cout << line << '\n' << std::flush;
    if (file_.is_open()) {
        file_ << line << '\n' << std::flush;
    }
    ringBuffer_.push_back(line);
    if (ringBuffer_.size() > kMaxRingEntries) {
        ringBuffer_.pop_front();
    }
}

std::vector<std::string> Logger::RecentLogs(size_t maxCount) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    size_t count = std::min(maxCount, ringBuffer_.size());
    out.reserve(count);
    auto startIt = ringBuffer_.end() - static_cast<ptrdiff_t>(count);
    for (auto it = startIt; it != ringBuffer_.end(); ++it) {
        out.push_back(*it);
    }
    return out;
}

void Logger::Debug(const std::string& component, const std::string& message) {
    Log(LogLevel::Debug, component, message);
}

void Logger::Info(const std::string& component, const std::string& message) {
    Log(LogLevel::Info, component, message);
}

void Logger::Warning(const std::string& component, const std::string& message) {
    Log(LogLevel::Warning, component, message);
}

void Logger::Error(const std::string& component, const std::string& message) {
    Log(LogLevel::Error, component, message);
}

}
