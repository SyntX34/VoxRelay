#pragma once

#include <mutex>
#include <string>

namespace voxrelay {

class ActivityLogger {
public:
    explicit ActivityLogger(const std::string& configFolder);

    void LogAudioPlay(const std::string& mapName,
                      const std::string& playerName,
                      const std::string& steamId,
                      int userId,
                      const std::string& title,
                      const std::string& uri);

    void LogAdminAction(const std::string& mapName,
                        const std::string& adminName,
                        const std::string& adminSteamId,
                        const std::string& action,
                        const std::string& details);

private:
    void AppendJsonLine(const std::string& filepath, const std::string& jsonLine);
    static std::string CurrentIsoTimestamp();

    std::string audioLogPath_;
    std::string adminLogPath_;
    std::mutex mutex_;
};

}
