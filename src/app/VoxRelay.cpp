#include "app/VoxRelay.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"
#include "game/Player.hpp"

#include <thread>

namespace voxrelay {

VoxRelay::VoxRelay(Config& config, AsyncClient& asyncClient)
    : config_(config),
      asyncClient_(asyncClient),
      sourcemodApi_(asyncClient),
      gameEvents_(asyncClient),
      forwards_(asyncClient),
      activityLogger_(config.Folder()) {}

void VoxRelay::Reload() {
    config_.Load();
    std::vector<ReloadCallback> cbs;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        cbs = reloadCallbacks_;
    }
    for (const auto& cb : cbs) {
        try {
            cb();
        } catch (const std::exception& ex) {
            Logger::Instance().Error("VoxRelay", std::string("Reload callback failed: ") + ex.what());
        }
    }
}

void VoxRelay::AddReloadCallback(ReloadCallback cb) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    reloadCallbacks_.push_back(std::move(cb));
}

void VoxRelay::OnPublish(const Json& obj) {
    std::string mod = obj.Get("module").AsString();
    if (mod == "gameevents") {
        gameEvents_.OnPublish(obj);
    } else if (mod == "forwards") {
        forwards_.OnPublish(obj);
    }
}

void VoxRelay::SayChat(const std::string& message, const std::shared_ptr<Player>& player) {
    const Json& chatCfg = config_.Get("Chat");
    std::string prefix = chatCfg.Get("Prefix").AsString("{cyan}[VoxRelay]{default} » ");
    size_t maxTotal = static_cast<size_t>(chatCfg.Get("MaxTotalLength").AsInt(976));
    size_t maxLine = static_cast<size_t>(chatCfg.Get("MaxLineLength").AsInt(244));

    std::string full = prefix + message;
    if (full.size() > maxTotal && maxTotal > 3) {
        full = full.substr(0, maxTotal - 3) + "...";
    }

    auto lines = Utils::WrapText(full, maxLine);
    for (const auto& line : lines) {
        std::thread([this, line]() {
            sourcemodApi_.CPrintToChatAll(line);
        }).detach();
    }

    if (player) {
        int immunity = static_cast<int>(config_.Get("AntiSpam").Get("ImmunityLevel").AsInt(4));
        if (player->admin.level < immunity) {
            double chatCd = config_.Get("AntiSpam").Get("ChatCooldown").AsDouble(15.0);
            double cooldown = static_cast<double>(lines.size()) * chatCd;
            double now = Utils::MonotonicSeconds();
            if (player->chatCooldown > now) {
                player->chatCooldown += cooldown;
            } else {
                player->chatCooldown = now + cooldown;
            }
        }
    }
}

void VoxRelay::SayPrivate(const std::shared_ptr<Player>& player, const std::string& message) {
    if (!player || player->index == 0) return;

    const Json& chatCfg = config_.Get("Chat");
    std::string prefix = chatCfg.Get("Prefix").AsString("{cyan}[VoxRelay]{default} » ");
    size_t maxTotal = static_cast<size_t>(chatCfg.Get("MaxTotalLength").AsInt(976));
    size_t maxLine = static_cast<size_t>(chatCfg.Get("MaxLineLength").AsInt(244));

    std::string full = prefix + message;
    if (full.size() > maxTotal && maxTotal > 3) {
        full = full.substr(0, maxTotal - 3) + "...";
    }

    auto lines = Utils::WrapText(full, maxLine);
    int clientIdx = player->index;
    for (const auto& line : lines) {
        std::thread([this, clientIdx, line]() {
            sourcemodApi_.CPrintToChat(clientIdx, line);
        }).detach();
    }
}

std::string VoxRelay::CurrentMap() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return currentMap_;
}

void VoxRelay::SetCurrentMap(const std::string& mapName) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    currentMap_ = mapName;
}

std::string VoxRelay::LastUrl() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return lastUrl_;
}

void VoxRelay::SetLastUrl(const std::string& url) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    lastUrl_ = url;
}

int VoxRelay::DisabledLevel() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return disabledLevel_;
}

void VoxRelay::SetDisabledLevel(int level) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    disabledLevel_ = level;
}

void VoxRelay::ResetDisableVotes() {
    std::lock_guard<std::mutex> lock(stateMutex_);
    disableVotes_.clear();
    disabledLevel_ = 0;
}

size_t VoxRelay::AddDisableVote(const std::string& uniqueId) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    disableVotes_.insert(uniqueId);
    return disableVotes_.size();
}

}
