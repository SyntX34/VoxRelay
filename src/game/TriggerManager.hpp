#pragma once

#include "core/Config.hpp"

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace voxrelay {

class TriggerManager {
public:
    TriggerManager(const std::string& configFolder,
                   const Config& config,
                   const std::string& configFilename = "triggers.json");

    bool Load();

    const std::string& SoundPath() const { return soundPath_; }
    std::unordered_map<std::string, std::vector<std::string>> VoiceTriggers() const;
    bool HasTrigger(const std::string& name) const;
    std::vector<std::string> GetSounds(const std::string& name) const;

private:
    const Config& config_;
    std::string configFilepath_;
    std::string soundPath_;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::vector<std::string>> voiceTriggers_;
};

}
