#include "game/BanManager.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace voxrelay {

BanManager::BanManager(const std::string& configFolder, const std::string& dbFilename) {
    namespace fs = std::filesystem;
    dbFilepath_ = (fs::weakly_canonical(fs::absolute(configFolder)) / dbFilename).string();
}

bool BanManager::Load() {
    std::lock_guard<std::mutex> lock(mutex_);
    records_.clear();
    nextId_ = 1;
    if (!std::filesystem::exists(dbFilepath_)) {
        return true;
    }

    try {
        std::ifstream ifs(dbFilepath_);
        if (!ifs.is_open()) return false;
        std::ostringstream oss;
        oss << ifs.rdbuf();
        Json root = Json::Parse(oss.str());
        nextId_ = root.Get("next_id").AsInt(1);

        const Json& arr = root.Get("ban_records");
        if (arr.IsArray()) {
            for (const auto& item : arr.AsArray()) {
                BanEntry e;
                e.id = item.Get("id").AsInt(0);
                e.uniqueId = item.Get("unique_id").AsString();
                e.name = item.Get("name").AsString();
                e.reason = item.Get("reason").AsString();
                e.bannedBy = item.Get("banned_by").AsString();
                e.createdAtEpoch = item.Get("created_at").AsInt(0);
                e.expiresAtEpoch = item.Get("expires_at").AsInt(0);
                e.unbannedBy = item.Get("unbanned_by").AsString();
                e.unbannedAtEpoch = item.Get("unbanned_at").AsInt(0);
                e.active = item.Get("active").AsBool(true);
                if (e.id >= nextId_) nextId_ = e.id + 1;
                if (!e.uniqueId.empty()) {
                    records_.push_back(std::move(e));
                }
            }
        }
        RefreshExpiredLocked();
        Logger::Instance().Info("BanManager", "Loaded " + std::to_string(records_.size()) + " ban record(s) from " + dbFilepath_);
        return true;
    } catch (const std::exception& ex) {
        Logger::Instance().Error("BanManager", std::string("Failed to load ban database: ") + ex.what());
        return false;
    }
}

bool BanManager::Save() {
    std::lock_guard<std::mutex> lock(mutex_);
    RefreshExpiredLocked();

    Json root = Json::MakeObject();
    root["schema_version"] = 1;
    root["next_id"] = nextId_;

    Json arr = Json::MakeArray();
    for (const auto& b : records_) {
        Json item = Json::MakeObject();
        item["id"] = b.id;
        item["unique_id"] = b.uniqueId;
        item["name"] = b.name;
        item["reason"] = b.reason;
        item["banned_by"] = b.bannedBy;
        item["created_at"] = b.createdAtEpoch;
        item["expires_at"] = b.expiresAtEpoch;
        item["unbanned_by"] = b.unbannedBy;
        item["unbanned_at"] = b.unbannedAtEpoch;
        item["active"] = b.active;
        arr.PushBack(std::move(item));
    }
    root["ban_records"] = std::move(arr);

    std::string tmpPath = dbFilepath_ + ".tmp";
    std::ofstream ofs(tmpPath);
    if (!ofs.is_open()) {
        Logger::Instance().Error("BanManager", "Failed to write " + tmpPath);
        return false;
    }
    ofs << root.Dump(1, true) << '\n';
    ofs.close();

    std::error_code ec;
    std::filesystem::rename(tmpPath, dbFilepath_, ec);
    if (ec) {
        std::filesystem::remove(dbFilepath_, ec);
        std::filesystem::rename(tmpPath, dbFilepath_, ec);
    }
    return !ec;
}

void BanManager::RefreshExpiredLocked() {
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    for (auto& b : records_) {
        if (b.active && b.expiresAtEpoch > 0 && b.expiresAtEpoch <= now) {
            b.active = false;
        }
    }
}

std::optional<BanEntry> BanManager::CheckBan(const std::string& uniqueId) {
    std::lock_guard<std::mutex> lock(mutex_);
    RefreshExpiredLocked();
    for (auto it = records_.rbegin(); it != records_.rend(); ++it) {
        if (it->active && it->uniqueId == uniqueId) {
            return *it;
        }
    }
    return std::nullopt;
}

void BanManager::AddBan(BanEntry entry) {
    if (entry.reason.size() > kMaxReasonLength) {
        entry.reason.resize(kMaxReasonLength);
    }
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    entry.createdAtEpoch = now;
    entry.active = true;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        RefreshExpiredLocked();
        for (auto& b : records_) {
            if (b.active && b.uniqueId == entry.uniqueId) {
                b.active = false;
            }
        }
        entry.id = nextId_++;
        records_.push_back(std::move(entry));
    }
    Save();
}

bool BanManager::RemoveBan(const std::string& query, const std::string& unbannedBy) {
    bool removed = false;
    std::string qLow = Utils::ToLower(query);
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    {
        std::lock_guard<std::mutex> lock(mutex_);
        RefreshExpiredLocked();
        for (auto& b : records_) {
            if (!b.active) continue;
            if (b.uniqueId == query ||
                Utils::ToLower(b.uniqueId) == qLow ||
                Utils::ToLower(b.name).find(qLow) != std::string::npos) {
                b.active = false;
                b.unbannedBy = unbannedBy;
                b.unbannedAtEpoch = now;
                removed = true;
            }
        }
    }
    if (removed) Save();
    return removed;
}

std::vector<BanEntry> BanManager::ActiveBans() {
    std::lock_guard<std::mutex> lock(mutex_);
    RefreshExpiredLocked();
    std::vector<BanEntry> out;
    for (const auto& b : records_) {
        if (b.active) out.push_back(b);
    }
    return out;
}

std::vector<BanEntry> BanManager::GetHistory(const std::string& query, size_t maxCount) {
    std::lock_guard<std::mutex> lock(mutex_);
    RefreshExpiredLocked();
    std::string qLow = Utils::ToLower(query);
    std::vector<BanEntry> out;
    for (auto it = records_.rbegin(); it != records_.rend(); ++it) {
        if (qLow.empty() ||
            it->uniqueId == query ||
            Utils::ToLower(it->uniqueId) == qLow ||
            Utils::ToLower(it->name).find(qLow) != std::string::npos) {
            out.push_back(*it);
            if (out.size() >= maxCount) break;
        }
    }
    return out;
}

}
