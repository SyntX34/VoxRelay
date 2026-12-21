#include "game/BanManager.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace voxrelay {

BanManager::BanManager(const std::string& configFolder, const std::string& configFilename) {
    namespace fs = std::filesystem;
    configFilepath_ = (fs::weakly_canonical(fs::absolute(configFolder)) / configFilename).string();
}

bool BanManager::Load() {
    std::lock_guard<std::mutex> lock(mutex_);
    bans_.clear();
    if (!std::filesystem::exists(configFilepath_)) {
        return true;
    }

    try {
        std::ifstream ifs(configFilepath_);
        if (!ifs.is_open()) return false;
        std::ostringstream oss;
        oss << ifs.rdbuf();
        Json root = Json::Parse(oss.str());
        const Json& arr = root.Get("bans");
        if (arr.IsArray()) {
            for (const auto& item : arr.AsArray()) {
                BanEntry e;
                e.uniqueId = item.Get("unique_id").AsString();
                e.name = item.Get("name").AsString();
                e.reason = item.Get("reason").AsString();
                e.bannedBy = item.Get("banned_by").AsString();
                e.expiresAtEpoch = item.Get("expires_at").AsInt(0);
                if (!e.uniqueId.empty()) {
                    bans_.push_back(std::move(e));
                }
            }
        }
        PruneExpiredLocked();
        Logger::Instance().Info("BanManager", "Loaded " + std::to_string(bans_.size()) + " active bans");
        return true;
    } catch (const std::exception& ex) {
        Logger::Instance().Error("BanManager", std::string("Failed to load bans: ") + ex.what());
        return false;
    }
}

bool BanManager::Save() {
    std::lock_guard<std::mutex> lock(mutex_);
    PruneExpiredLocked();

    Json root = Json::MakeObject();
    Json arr = Json::MakeArray();
    for (const auto& b : bans_) {
        Json item = Json::MakeObject();
        item["unique_id"] = b.uniqueId;
        item["name"] = b.name;
        item["reason"] = b.reason;
        item["banned_by"] = b.bannedBy;
        item["expires_at"] = b.expiresAtEpoch;
        arr.PushBack(std::move(item));
    }
    root["bans"] = std::move(arr);

    std::ofstream ofs(configFilepath_);
    if (!ofs.is_open()) {
        Logger::Instance().Error("BanManager", "Failed to save " + configFilepath_);
        return false;
    }
    ofs << root.Dump(1, true) << '\n';
    return true;
}

void BanManager::PruneExpiredLocked() {
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    bans_.erase(
        std::remove_if(bans_.begin(), bans_.end(), [now](const BanEntry& b) {
            return b.expiresAtEpoch > 0 && b.expiresAtEpoch <= now;
        }),
        bans_.end());
}

std::optional<BanEntry> BanManager::CheckBan(const std::string& uniqueId) {
    std::lock_guard<std::mutex> lock(mutex_);
    PruneExpiredLocked();
    for (const auto& b : bans_) {
        if (b.uniqueId == uniqueId) return b;
    }
    return std::nullopt;
}

void BanManager::AddBan(const BanEntry& entry) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        bool updated = false;
        for (auto& b : bans_) {
            if (b.uniqueId == entry.uniqueId) {
                b = entry;
                updated = true;
                break;
            }
        }
        if (!updated) {
            bans_.push_back(entry);
        }
    }
    Save();
}

bool BanManager::RemoveBan(const std::string& query) {
    bool removed = false;
    std::string qLow = Utils::ToLower(query);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = std::remove_if(bans_.begin(), bans_.end(), [&](const BanEntry& b) {
            return b.uniqueId == query ||
                   Utils::ToLower(b.uniqueId) == qLow ||
                   Utils::ToLower(b.name).find(qLow) != std::string::npos;
        });
        if (it != bans_.end()) {
            bans_.erase(it, bans_.end());
            removed = true;
        }
    }
    if (removed) Save();
    return removed;
}

std::vector<BanEntry> BanManager::ActiveBans() {
    std::lock_guard<std::mutex> lock(mutex_);
    PruneExpiredLocked();
    return bans_;
}

}
