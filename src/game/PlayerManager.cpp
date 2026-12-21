#include "game/PlayerManager.hpp"
#include "app/VoxRelay.hpp"
#include "audio/AudioManager.hpp"
#include "core/Logger.hpp"

#include <thread>

namespace voxrelay {

PlayerManager::PlayerManager(VoxRelay& app,
                             AudioManager& audioManager,
                             AccessManager& accessManager,
                             SourcemodConfig& sourcemodConfig)
    : app_(app),
      audioManager_(audioManager),
      accessManager_(accessManager),
      sourcemodConfig_(sourcemodConfig) {}

void PlayerManager::Setup() {
    app_.GetGameEvents().Hook("player_connect", [this](const Json& d) {
        OnPlayerConnect(
            d.Get("name").AsString(),
            static_cast<int>(d.Get("index").AsInt(0)),
            static_cast<int>(d.Get("userid").AsInt(0)),
            d.Get("networkid").AsString(),
            d.Get("address").AsString(),
            static_cast<int>(d.Get("bot").AsInt(0))
        );
    });

    app_.GetGameEvents().Hook("player_activate", [this](const Json& d) {
        OnPlayerActivate(static_cast<int>(d.Get("userid").AsInt(0)));
    });

    app_.GetForwards().Hook("OnClientPostAdminCheck", [this](const Json& d) {
        OnClientPostAdminCheck(static_cast<int>(d.Get("client").AsInt(0)));
    });

    app_.GetGameEvents().Hook("player_info", [this](const Json& d) {
        OnPlayerInfo(
            d.Get("name").AsString(),
            static_cast<int>(d.Get("index").AsInt(0)),
            static_cast<int>(d.Get("userid").AsInt(0)),
            d.Get("networkid").AsString(),
            static_cast<int>(d.Get("bot").AsInt(0))
        );
    });

    app_.GetGameEvents().Hook("player_disconnect", [this](const Json& d) {
        OnPlayerDisconnect(
            static_cast<int>(d.Get("userid").AsInt(0)),
            d.Get("reason").AsString(),
            d.Get("name").AsString(),
            d.Get("networkid").AsString(),
            static_cast<int>(d.Get("bot").AsInt(0))
        );
    });

    app_.GetGameEvents().Hook("server_spawn", [this](const Json& d) {
        OnServerSpawn(d.Get("mapname").AsString());
    });
}

void PlayerManager::OnPlayerConnect(const std::string& name, int index, int userId,
                                    const std::string& networkId, const std::string& address, int bot) {
    int slot = index + 1;
    if (slot < 1 || slot > Clients::MAXPLAYERS) return;

    Logger::Instance().Info("PlayerManager",
        "OnConnect(name=" + name + ", index=" + std::to_string(slot) +
        ", userid=" + std::to_string(userId) + ", networkid=" + networkId +
        ", address=" + address + ", bot=" + std::to_string(bot) + ")");

    std::lock_guard<std::mutex> lock(mutex_);
    playerCount_++;
    if (players_[slot]) {
        Logger::Instance().Error("PlayerManager", "Player already exists at slot " + std::to_string(slot) + ", overwriting");
    }

    auto player = std::make_shared<Player>(slot, userId, networkId, address, name);
    auto adminOverride = accessManager_.GetAdmin(player->uniqueId);
    if (adminOverride.has_value()) {
        player->admin = *adminOverride;
    }

    auto it = audioStorage_.find(player->uniqueId);
    if (it != audioStorage_.end() && it->second) {
        player->audioStorage = it->second;
    } else {
        audioStorage_[player->uniqueId] = player->audioStorage;
    }

    players_[slot] = player;
    player->OnConnect();
}

void PlayerManager::OnPlayerActivate(int userId) {
    auto player = FindUserId(userId);
    if (!player) return;
    Logger::Instance().Info("PlayerManager", "OnActivate(index=" + std::to_string(player->index) +
        ", userid=" + std::to_string(userId) + ")");
    player->OnActivate();
}

void PlayerManager::OnClientPostAdminCheck(int client) {
    if (client < 1 || client > Clients::MAXPLAYERS) return;
    std::shared_ptr<Player> player;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        player = players_[client];
    }
    if (!player) return;

    std::thread([this, player]() {
        uint32_t flagBits = static_cast<uint32_t>(app_.GetSourceModAPI().GetUserFlagBits(player->index));
        player->OnClientPostAdminCheck(flagBits, sourcemodConfig_);
    }).detach();
}

void PlayerManager::OnPlayerInfo(const std::string& name, int index, int userId,
                                 const std::string& networkId, int bot) {
    int slot = index + 1;
    if (slot < 1 || slot > Clients::MAXPLAYERS) return;
    std::shared_ptr<Player> existing;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        existing = players_[slot];
    }
    if (!existing) {
        OnPlayerConnect(name, index, userId, networkId, "", bot);
    } else {
        existing->OnInfo(name);
    }
}

void PlayerManager::OnPlayerDisconnect(int userId, const std::string& reason,
                                       const std::string& name, const std::string& networkId, int) {
    std::shared_ptr<Player> player;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        playerCount_ = std::max(0, playerCount_ - 1);
        for (auto& p : players_) {
            if (p && p->userId == userId) {
                player = p;
                audioStorage_[p->uniqueId] = p->audioStorage;
                p.reset();
                break;
            }
        }
    }
    if (!player) return;

    Logger::Instance().Info("PlayerManager",
        "OnDisconnect(index=" + std::to_string(player->index) + ", userid=" + std::to_string(userId) +
        ", reason=" + reason + ", name=" + name + ", networkid=" + networkId + ")");

    player->OnDisconnect(reason);
    audioManager_.OnDisconnect(player);
}

void PlayerManager::OnServerSpawn(const std::string& mapName) {
    Logger::Instance().Info("PlayerManager", "ServerSpawn(mapname=" + mapName + ")");
    app_.SetCurrentMap(mapName);
    accessManager_.Load();

    bool stopOnMapChange = app_.GetConfig().Get("AntiSpam").Get("StopOnMapChange").AsBool(true);
    std::vector<std::shared_ptr<Player>> activePlayers;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        playerCount_ = 0;
        audioStorage_.clear();
        for (int i = 1; i <= Clients::MAXPLAYERS; ++i) {
            if (players_[i]) {
                playerCount_++;
                activePlayers.push_back(players_[i]);
            }
        }
    }

    for (auto& player : activePlayers) {
        if (stopOnMapChange) {
            audioManager_.OnDisconnect(player);
        }
        player->OnDisconnect("mapchange");
        auto adminOverride = accessManager_.GetAdmin(player->uniqueId);
        if (adminOverride.has_value()) {
            player->admin = *adminOverride;
        }
        player->audioStorage = std::make_shared<AudioStorage>();
        player->OnConnect();
        std::lock_guard<std::mutex> lock(mutex_);
        audioStorage_[player->uniqueId] = player->audioStorage;
    }
}

std::shared_ptr<Player> PlayerManager::FindUniqueId(const std::string& uniqueId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& p : players_) {
        if (p && p->uniqueId == uniqueId) return p;
    }
    return nullptr;
}

std::shared_ptr<Player> PlayerManager::FindUserId(int userId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& p : players_) {
        if (p && p->userId == userId) return p;
    }
    return nullptr;
}

std::shared_ptr<Player> PlayerManager::FindName(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& p : players_) {
        if (p && p->name == name) return p;
    }
    return nullptr;
}

std::vector<std::shared_ptr<Player>> PlayerManager::AllPlayers() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::shared_ptr<Player>> out;
    for (const auto& p : players_) {
        if (p) out.push_back(p);
    }
    return out;
}

int PlayerManager::PlayerCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return playerCount_;
}

std::shared_ptr<Player> PlayerManager::CreateConsolePlayer() {
    auto p = std::make_shared<Player>(0, 0, "[CONSOLE]", "127.0.0.1", "CONSOLE");
    p->admin.name = "CONSOLE";
    p->admin.uniqueId = "[CONSOLE]";
    p->admin.level = 100;
    p->admin.flagBits = 0;
    return p;
}

}
