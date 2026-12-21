#include "core/ActivityLogger.hpp"
#include "core/Json.hpp"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace voxrelay {

ActivityLogger::ActivityLogger(const std::string& configFolder) {
    namespace fs = std::filesystem;
    fs::path logsDir = fs::weakly_canonical(fs::absolute(configFolder)) / "logs";
    std::error_code ec;
    fs::create_directories(logsDir, ec);
    audioLogPath_ = (logsDir / "audio_log.jsonl").string();
    adminLogPath_ = (logsDir / "admin_log.jsonl").string();
}

std::string ActivityLogger::CurrentIsoTimestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &t);
#else
    localtime_r(&t, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%dT%H:%M:%S");
    return oss.str();
}

void ActivityLogger::AppendJsonLine(const std::string& filepath, const std::string& jsonLine) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ofstream ofs(filepath, std::ios::out | std::ios::app);
    if (ofs.is_open()) {
        ofs << jsonLine << '\n';
    }
}

void ActivityLogger::LogAudioPlay(const std::string& mapName,
                                  const std::string& playerName,
                                  const std::string& steamId,
                                  int userId,
                                  const std::string& title,
                                  const std::string& uri) {
    Json obj = Json::MakeObject();
    obj["timestamp"] = CurrentIsoTimestamp();
    obj["map"] = mapName.empty() ? "unknown" : mapName;
    obj["player_name"] = playerName;
    obj["steam_id"] = steamId;
    obj["user_id"] = userId;
    obj["title"] = title;
    obj["uri"] = uri;
    AppendJsonLine(audioLogPath_, obj.Dump(-1));
}

void ActivityLogger::LogAdminAction(const std::string& mapName,
                                    const std::string& adminName,
                                    const std::string& adminSteamId,
                                    const std::string& action,
                                    const std::string& details) {
    Json obj = Json::MakeObject();
    obj["timestamp"] = CurrentIsoTimestamp();
    obj["map"] = mapName.empty() ? "unknown" : mapName;
    obj["admin_name"] = adminName;
    obj["admin_steam_id"] = adminSteamId;
    obj["action"] = action;
    obj["details"] = details;
    AppendJsonLine(adminLogPath_, obj.Dump(-1));
}

}
