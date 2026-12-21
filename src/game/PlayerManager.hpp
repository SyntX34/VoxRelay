#pragma once

#include "core/Constants.hpp"
#include "game/AccessManager.hpp"
#include "game/Player.hpp"
#include "game/Sourcemod.hpp"

#include <array>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace voxrelay {

class VoxRelay;
class AudioManager;

class PlayerManager {
public:
    PlayerManager(VoxRelay& app,
                  AudioManager& audioManager,
                  AccessManager& accessManager,
                  SourcemodConfig& sourcemodConfig);

    void Setup();

    void OnPlayerConnect(const std::string& name, int index, int userId,
                         const std::string& networkId, const std::string& address, int bot);
    void OnPlayerActivate(int userId);
    void OnClientPostAdminCheck(int client);
    void OnPlayerInfo(const std::string& name, int index, int userId,
                      const std::string& networkId, int bot);
    void OnPlayerDisconnect(int userId, const std::string& reason,
                            const std::string& name, const std::string& networkId, int bot);
    void OnServerSpawn(const std::string& mapName);

    std::shared_ptr<Player> FindUniqueId(const std::string& uniqueId) const;
    std::shared_ptr<Player> FindUserId(int userId) const;
    std::shared_ptr<Player> FindName(const std::string& name) const;
    std::vector<std::shared_ptr<Player>> AllPlayers() const;
    int PlayerCount() const;

    static std::shared_ptr<Player> CreateConsolePlayer();

private:
    VoxRelay& app_;
    AudioManager& audioManager_;
    AccessManager& accessManager_;
    SourcemodConfig& sourcemodConfig_;

    mutable std::mutex mutex_;
    std::array<std::shared_ptr<Player>, Clients::MAXPLAYERS + 1> players_{};
    std::unordered_map<std::string, std::shared_ptr<AudioStorage>> audioStorage_;
    int playerCount_ = 0;
};

}
