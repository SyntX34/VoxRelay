#include "game/TriggerManager.hpp"
#include "core/Json.hpp"
#include "core/Logger.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace voxrelay {

TriggerManager::TriggerManager(const std::string& configFolder,
                               const Config& config,
                               const std::string& configFilename)
    : config_(config) {
    namespace fs = std::filesystem;
    configFilepath_ = (fs::weakly_canonical(fs::absolute(configFolder)) / configFilename).string();
    soundPath_ = config_.Get("Sounds").Get("Path").AsString("sounds");
}

bool TriggerManager::Load() {
    namespace fs = std::filesystem;
    std::lock_guard<std::mutex> lock(mutex_);
    soundPath_ = config_.Get("Sounds").Get("Path").AsString("sounds");
    Logger::Instance().Info("TriggerManager", "Loading triggers from " + configFilepath_);

    try {
        std::ifstream ifs(configFilepath_);
        if (!ifs.is_open()) {
            Logger::Instance().Error("TriggerManager", "Unable to open " + configFilepath_);
            return false;
        }
        std::ostringstream oss;
        oss << ifs.rdbuf();
        Json root = Json::Parse(oss.str());
        voiceTriggers_.clear();

        if (root.IsArray()) {
            for (const auto& entry : root.AsArray()) {
                std::vector<std::string> sounds;
                const Json& soundField = entry.Get("sound");
                if (soundField.IsString()) {
                    sounds.push_back(soundField.AsString());
                } else if (soundField.IsArray()) {
                    for (const auto& s : soundField.AsArray()) {
                        if (s.IsString()) sounds.push_back(s.AsString());
                    }
                }

                const Json& namesField = entry.Get("names");
                if (namesField.IsArray()) {
                    for (const auto& n : namesField.AsArray()) {
                        if (!n.IsString()) continue;
                        voiceTriggers_[n.AsString()] = sounds;
                    }
                }

                for (const auto& s : sounds) {
                    fs::path full = fs::absolute(fs::path(soundPath_) / s);
                    if (!fs::exists(full)) {
                        Logger::Instance().Warning("TriggerManager", "Sound path " + full.string() + " does not exist");
                    }
                }
            }
        }
        return true;
    } catch (const std::exception& ex) {
        Logger::Instance().Error("TriggerManager", std::string("Load failed: ") + ex.what());
        return false;
    }
}

std::unordered_map<std::string, std::vector<std::string>> TriggerManager::VoiceTriggers() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return voiceTriggers_;
}

bool TriggerManager::HasTrigger(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return voiceTriggers_.find(name) != voiceTriggers_.end();
}

std::vector<std::string> TriggerManager::GetSounds(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voiceTriggers_.find(name);
    if (it == voiceTriggers_.end()) return {};
    return it->second;
}

}
