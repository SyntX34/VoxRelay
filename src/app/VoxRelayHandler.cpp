#include "app/VoxRelayHandler.hpp"
#include "core/Logger.hpp"

#include <chrono>
#include <thread>

namespace voxrelay {

VoxRelayHandler::VoxRelayHandler(Config& config) : config_(config) {
    InitModules();
}

VoxRelayHandler::~VoxRelayHandler() {
    StopAllAudio();
    if (asyncClient_) {
        asyncClient_->Disconnect();
    }
}

void VoxRelayHandler::InitModules() {
    accessManager_ = std::make_unique<AccessManager>(config_.Folder());
    accessManager_->Load();

    banManager_ = std::make_unique<BanManager>(config_.Folder());
    banManager_->Load();

    triggerManager_ = std::make_unique<TriggerManager>(config_.Folder(), config_);
    triggerManager_->Load();

    sourcemodConfig_ = std::make_unique<SourcemodConfig>(config_.Folder(), config_);
    sourcemodConfig_->Load();

    const Json& smCfg = config_.Get("SMAPIServer");
    int reconnectMs = static_cast<int>(config_.Get("Network").Get("ReconnectDelayMs").AsInt(1000));
    asyncClient_ = std::make_unique<AsyncClient>(
        smCfg.Get("Host").AsString("127.0.0.1"),
        static_cast<uint16_t>(smCfg.Get("Port").AsInt(27014)),
        reconnectMs
    );

    app_ = std::make_unique<VoxRelay>(config_, *asyncClient_);
    app_->AddReloadCallback([this]() { OnReload(); });

    asyncClient_->SetOnPublish([this](const Json& obj) { app_->OnPublish(obj); });
    asyncClient_->SetOnDisconnect([this](const std::string& reason) {
        Logger::Instance().Warning("VoxRelayHandler", "Disconnected from SMAPIServer: " + reason);
        disconnected_ = true;
    });

    audioManager_ = std::make_unique<AudioManager>(*app_);
    playerManager_ = std::make_unique<PlayerManager>(*app_, *audioManager_, *accessManager_, *sourcemodConfig_);
    commandHandler_ = std::make_unique<CommandHandler>(*app_, *accessManager_, *banManager_, *playerManager_, *audioManager_, *triggerManager_);
}

void VoxRelayHandler::ConnectAndHook(const std::atomic<bool>& stopFlag) {
    disconnected_ = false;
    if (!asyncClient_->ConnectBlocking(stopFlag)) return;

    app_->GetGameEvents().Register({"player_connect", "player_activate"});
    app_->GetForwards().Register({"OnClientPostAdminCheck"});

    playerManager_->Setup();
    commandHandler_->Setup();

    app_->GetGameEvents().Hook("server_spawn", [this](const Json&) {
        app_->ResetDisableVotes();
    });

    app_->GetGameEvents().Hook("player_say", [this](const Json& d) {
        int userid = static_cast<int>(d.Get("userid").AsInt(0));
        if (userid == 0) return;
        std::string text = d.Get("text").AsString();
        auto player = playerManager_->FindUserId(userid);
        if (!player) return;
        std::thread([this, text, player]() {
            commandHandler_->HandleCommand(text, player);
        }).detach();
    });

    app_->GetGameEvents().Replay({"player_connect", "player_activate"});
    app_->GetForwards().Replay({"OnClientPostAdminCheck"});
}

void VoxRelayHandler::Run(const std::atomic<bool>& stopFlag) {
    while (!stopFlag.load()) {
        ConnectAndHook(stopFlag);
        while (!stopFlag.load() && !disconnected_.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        if (stopFlag.load()) break;
        Logger::Instance().Info("VoxRelayHandler", "Reinitializing modules after disconnect...");
        InitModules();
    }
}

void VoxRelayHandler::OnReload() {
    Logger::Instance().Info("VoxRelayHandler", "Full configuration & cache reload triggered");
    config_.Load();
    accessManager_->Load();
    banManager_->Load();
    triggerManager_->Load();
    sourcemodConfig_->Load();
    if (audioManager_) {
        audioManager_->ClearQueue();
        audioManager_->ClearHistory();
        audioManager_->SetFx(AudioFxSettings{});
    }
    app_->SetLastUrl("");
    for (auto& player : playerManager_->AllPlayers()) {
        auto adminOverride = accessManager_->GetAdmin(player->uniqueId);
        if (adminOverride.has_value()) {
            player->admin = *adminOverride;
        }
    }
    commandHandler_->Reload();
    Logger::Instance().Info("VoxRelayHandler", "Configuration & cache reload completed");
}

void VoxRelayHandler::StopAllAudio() {
    if (audioManager_) {
        audioManager_->StopAll();
    }
}

void VoxRelayHandler::ExecConsoleCommand(const std::string& command) {
    if (!commandHandler_) return;
    auto console = PlayerManager::CreateConsolePlayer();
    std::thread([this, command, console]() {
        commandHandler_->HandleCommand(command, console);
    }).detach();
}

}
