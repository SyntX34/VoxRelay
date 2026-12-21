#pragma once

#include "core/ActivityLogger.hpp"
#include "core/Config.hpp"
#include "net/AsyncClient.hpp"
#include "net/SourceModAPI.hpp"
#include "net/Subscribe.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace voxrelay {

class Player;

class VoxRelay {
public:
    using ReloadCallback = std::function<void()>;

    VoxRelay(Config& config, AsyncClient& asyncClient);

    void Reload();
    void AddReloadCallback(ReloadCallback cb);

    void OnPublish(const Json& obj);
    void SayChat(const std::string& message, const std::shared_ptr<Player>& player = nullptr);
    void SayPrivate(const std::shared_ptr<Player>& player, const std::string& message);

    Config& GetConfig() { return config_; }
    const Config& GetConfig() const { return config_; }
    SourceModAPI& GetSourceModAPI() { return sourcemodApi_; }
    GameEvents& GetGameEvents() { return gameEvents_; }
    Forwards& GetForwards() { return forwards_; }
    ActivityLogger& GetActivityLogger() { return activityLogger_; }

    std::string CurrentMap() const;
    void SetCurrentMap(const std::string& mapName);

    std::string LastUrl() const;
    void SetLastUrl(const std::string& url);

    int DisabledLevel() const;
    void SetDisabledLevel(int level);
    void ResetDisableVotes();
    size_t AddDisableVote(const std::string& uniqueId);

private:
    Config& config_;
    AsyncClient& asyncClient_;
    SourceModAPI sourcemodApi_;
    GameEvents gameEvents_;
    Forwards forwards_;
    ActivityLogger activityLogger_;

    mutable std::mutex stateMutex_;
    std::string currentMap_;
    std::string lastUrl_;
    std::set<std::string> disableVotes_;
    int disabledLevel_ = 0;
    std::vector<ReloadCallback> reloadCallbacks_;
};

}
