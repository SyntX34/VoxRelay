#pragma once

#include "app/CommandHandler.hpp"
#include "app/VoxRelay.hpp"
#include "audio/AudioManager.hpp"
#include "core/Config.hpp"
#include "game/AccessManager.hpp"
#include "game/BanManager.hpp"
#include "game/PlayerManager.hpp"
#include "game/Sourcemod.hpp"
#include "game/TriggerManager.hpp"
#include "net/AsyncClient.hpp"

#include <atomic>
#include <memory>
#include <string>

namespace voxrelay {

class VoxRelayHandler {
public:
    explicit VoxRelayHandler(Config& config);
    ~VoxRelayHandler();

    void Run(const std::atomic<bool>& stopFlag);
    void StopAllAudio();
    void ExecConsoleCommand(const std::string& command);

    Config& GetConfig() { return config_; }
    VoxRelay* GetApp() { return app_.get(); }
    AudioManager* GetAudioManager() { return audioManager_.get(); }
    PlayerManager* GetPlayerManager() { return playerManager_.get(); }
    TriggerManager* GetTriggerManager() { return triggerManager_.get(); }
    AccessManager* GetAccessManager() { return accessManager_.get(); }
    BanManager* GetBanManager() { return banManager_.get(); }
    bool IsConnected() const { return asyncClient_ && asyncClient_->IsConnected(); }
    void TriggerReload() { if (app_) app_->Reload(); }

private:
    void InitModules();
    void ConnectAndHook(const std::atomic<bool>& stopFlag);
    void OnReload();

    Config& config_;
    std::unique_ptr<AccessManager> accessManager_;
    std::unique_ptr<BanManager> banManager_;
    std::unique_ptr<TriggerManager> triggerManager_;
    std::unique_ptr<SourcemodConfig> sourcemodConfig_;
    std::unique_ptr<AsyncClient> asyncClient_;
    std::unique_ptr<VoxRelay> app_;
    std::unique_ptr<AudioManager> audioManager_;
    std::unique_ptr<PlayerManager> playerManager_;
    std::unique_ptr<CommandHandler> commandHandler_;
    std::atomic<bool> disconnected_{false};
};

}
