#include "game/AccessManager.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace voxrelay {

AccessManager::AccessManager(const std::string& configFolder, const std::string& configFilename) {
    namespace fs = std::filesystem;
    configFilepath_ = (fs::weakly_canonical(fs::absolute(configFolder)) / configFilename).string();
}

bool AccessManager::Load() {
    std::lock_guard<std::mutex> lock(mutex_);
    Logger::Instance().Info("AccessManager", "Loading access from " + configFilepath_);
    try {
        std::ifstream ifs(configFilepath_);
        if (!ifs.is_open()) {
            Logger::Instance().Error("AccessManager", "Unable to open " + configFilepath_);
            return false;
        }
        std::ostringstream oss;
        oss << ifs.rdbuf();
        accessJson_ = Json::Parse(oss.str());
        admins_.clear();

        const Json& arr = accessJson_.Get("admins");
        if (arr.IsArray()) {
            for (const auto& entry : arr.AsArray()) {
                SourcemodAdmin adm;
                adm.name = entry.Get("name").AsString();
                adm.uniqueId = entry.Get("unique_id").AsString();
                adm.level = static_cast<int>(entry.Get("level").AsInt(0));
                admins_.push_back(std::move(adm));
            }
        }
        Logger::Instance().Info("AccessManager", "Loaded " + std::to_string(admins_.size()) + " admin entries");
        return true;
    } catch (const std::exception& ex) {
        Logger::Instance().Error("AccessManager", std::string("Load failed: ") + ex.what());
        return false;
    }
}

bool AccessManager::Save() {
    std::lock_guard<std::mutex> lock(mutex_);
    Logger::Instance().Info("AccessManager", "Saving " + std::to_string(admins_.size()) + " admin entries to " + configFilepath_);

    if (!accessJson_.IsObject()) {
        accessJson_ = Json::MakeObject();
    }
    if (!accessJson_.Contains("admins") || !accessJson_.Get("admins").IsArray()) {
        accessJson_["admins"] = Json::MakeArray();
    }

    auto& arr = accessJson_["admins"].AsArray();
    for (const auto& admin : admins_) {
        Json cfg = Json::MakeObject();
        cfg["name"] = admin.name;
        cfg["level"] = admin.level;
        cfg["unique_id"] = admin.uniqueId;

        bool found = false;
        for (auto& existing : arr) {
            if (existing.Get("unique_id").AsString() == admin.uniqueId) {
                existing = cfg;
                found = true;
                break;
            }
        }
        if (!found) {
            arr.push_back(std::move(cfg));
        }
    }

    std::sort(arr.begin(), arr.end(), [](const Json& a, const Json& b) {
        return a.Get("level").AsInt(0) > b.Get("level").AsInt(0);
    });

    std::ofstream ofs(configFilepath_);
    if (!ofs.is_open()) {
        Logger::Instance().Error("AccessManager", "Failed to write " + configFilepath_);
        return false;
    }
    ofs << accessJson_.Dump(1, true) << '\n';
    return true;
}

std::optional<SourcemodAdmin> AccessManager::GetAdmin(const std::string& uniqueId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& a : admins_) {
        if (a.uniqueId == uniqueId) return a;
    }
    return std::nullopt;
}

void AccessManager::SetAdmin(const std::string& uniqueId, const SourcemodAdmin& admin) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& a : admins_) {
        if (a.uniqueId == uniqueId) {
            a = admin;
            return;
        }
    }
    admins_.push_back(admin);
}

std::optional<SourcemodAdmin> AccessManager::RemoveAdmin(const std::string& query) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string qLow = Utils::ToLower(query);
    std::optional<SourcemodAdmin> removed;

    for (auto it = admins_.begin(); it != admins_.end(); ++it) {
        if (it->uniqueId == query ||
            Utils::ToLower(it->uniqueId) == qLow ||
            Utils::ToLower(it->name) == qLow) {
            removed = *it;
            admins_.erase(it);
            break;
        }
    }

    if (removed.has_value() && accessJson_.IsObject() && accessJson_.Get("admins").IsArray()) {
        auto& arr = accessJson_["admins"].AsArray();
        arr.erase(
            std::remove_if(arr.begin(), arr.end(), [&](const Json& item) {
                return item.Get("unique_id").AsString() == removed->uniqueId;
            }),
            arr.end());
    }
    return removed;
}

std::vector<SourcemodAdmin> AccessManager::Admins() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return admins_;
}

}
