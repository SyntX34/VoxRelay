#pragma once

#include "core/Json.hpp"
#include "game/Sourcemod.hpp"

#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace voxrelay {

class AccessManager {
public:
    explicit AccessManager(const std::string& configFolder, const std::string& configFilename = "admins.json");

    bool Load();
    bool Save();

    std::optional<SourcemodAdmin> GetAdmin(const std::string& uniqueId) const;
    void SetAdmin(const std::string& uniqueId, const SourcemodAdmin& admin);
    std::optional<SourcemodAdmin> RemoveAdmin(const std::string& query);
    std::vector<SourcemodAdmin> Admins() const;

private:
    std::string configFilepath_;
    mutable std::mutex mutex_;
    Json accessJson_;
    std::vector<SourcemodAdmin> admins_;
};

}
