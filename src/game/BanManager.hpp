#pragma once

#include "core/Json.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace voxrelay {

struct BanEntry {
    int64_t id = 0;
    std::string uniqueId;
    std::string name;
    std::string reason;
    std::string bannedBy;
    int64_t createdAtEpoch = 0;
    int64_t expiresAtEpoch = 0; /* 0 = permanent */
    std::string unbannedBy;
    int64_t unbannedAtEpoch = 0;
    bool active = true;
};

class BanManager {
public:
    static constexpr size_t kMaxReasonLength = 256;

    explicit BanManager(const std::string& configFolder, const std::string& dbFilename = "voxrelay.db");

    bool Load();
    bool Save();

    std::optional<BanEntry> CheckBan(const std::string& uniqueId);
    void AddBan(BanEntry entry);
    bool RemoveBan(const std::string& query, const std::string& unbannedBy = "CONSOLE");
    std::vector<BanEntry> ActiveBans();
    std::vector<BanEntry> GetHistory(const std::string& query, size_t maxCount = 10);

private:
    void RefreshExpiredLocked();

    std::string dbFilepath_;
    mutable std::mutex mutex_;
    int64_t nextId_ = 1;
    std::vector<BanEntry> records_;
};

}
