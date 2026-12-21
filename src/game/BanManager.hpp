#pragma once

#include "core/Json.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace voxrelay {

struct BanEntry {
    std::string uniqueId;
    std::string name;
    std::string reason;
    std::string bannedBy;
    int64_t expiresAtEpoch = 0; /* 0 = permanent */
};

class BanManager {
public:
    explicit BanManager(const std::string& configFolder, const std::string& configFilename = "bans.json");

    bool Load();
    bool Save();

    std::optional<BanEntry> CheckBan(const std::string& uniqueId);
    void AddBan(const BanEntry& entry);
    bool RemoveBan(const std::string& query);
    std::vector<BanEntry> ActiveBans();

private:
    void PruneExpiredLocked();

    std::string configFilepath_;
    mutable std::mutex mutex_;
    std::vector<BanEntry> bans_;
};

}
