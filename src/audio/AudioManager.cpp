#include "audio/AudioManager.hpp"
#include "app/VoxRelay.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <thread>

namespace voxrelay {

AudioManager::AudioManager(VoxRelay& app)
    : app_(app), antiSpam_(app), advertiser_(app) {}

bool AudioManager::CheckLimits(const std::shared_ptr<Player>& player) {
    if (!player || !player->audioStorage) return true;
    const Json& limits = app_.GetConfig().Get("AudioLimits");
    std::string lvlKey = std::to_string(player->admin.level);
    if (!limits.Contains(lvlKey)) return true;

    const Json& lvlCfg = limits.Get(lvlKey);
    int maxUses = static_cast<int>(lvlCfg.Get("Uses").AsInt(-1));
    double totalTime = lvlCfg.Get("TotalTime").AsDouble(-1.0);
    double delayFactor = lvlCfg.Get("DelayFactor").AsDouble(0.0);

    if (maxUses >= 0 && player->audioStorage->uses >= maxUses) {
        app_.SayPrivate(player, "You have used up all of your free uses! (" + std::to_string(maxUses) + " uses)");
        return false;
    }

    if (totalTime >= 0.0 && player->audioStorage->timeUsed >= totalTime) {
        std::ostringstream oss;
        oss << "You have used up all of your free time! (" << totalTime << " seconds)";
        app_.SayPrivate(player, oss.str());
        return false;
    }

    double timeElapsed = Utils::MonotonicSeconds() - player->audioStorage->lastUse;
    double useDelay = player->audioStorage->lastUseLength * delayFactor;
    if (timeElapsed < useDelay) {
        int remaining = static_cast<int>(std::round(useDelay - timeElapsed));
        app_.SayPrivate(player, "You are currently on cooldown! (" + std::to_string(remaining) + " seconds left)");
        return false;
    }

    return true;
}

void AudioManager::Stop(const std::shared_ptr<Player>& player, const std::string& extra) {
    int level = player->admin.level;
    const Json& antiSpamCfg = app_.GetConfig().Get("AntiSpam");
    int stopLevel = static_cast<int>(antiSpamCfg.Get("StopLevel").AsInt(3));
    int stopVotesReq = static_cast<int>(antiSpamCfg.Get("StopVotesRequired").AsInt(3));

    auto clips = SnapshotClips();
    if (clips.empty()) {
        app_.SayPrivate(player, "No audio is currently playing.");
        return;
    }

    std::string extraLower = Utils::ToLower(extra);
    int stoppedCount = 0;

    for (auto& clip : clips) {
        auto clipPlayer = clip->GetPlayer();
        if (!clipPlayer) continue;
        if (!extraLower.empty() && Utils::ToLower(clipPlayer->name).find(extraLower) == std::string::npos) {
            continue;
        }

        bool canStop = false;
        if (player->userId == clipPlayer->userId) {
            canStop = true;
        } else if (level >= stopLevel) {
            canStop = true;
        } else if (level > clip->Level()) {
            canStop = true;
        } else {
            clip->StopVotes().insert(player->userId);
            int votesNeeded = stopVotesReq - static_cast<int>(clip->StopVotes().size());
            if (votesNeeded <= 0) {
                canStop = true;
            } else {
                app_.SayPrivate(player, "Need " + std::to_string(votesNeeded) +
                    " more !stop(s) to stop " + clipPlayer->name + "'s sound.");
                continue;
            }
        }

        if (canStop && clip->Stop()) {
            stoppedCount++;
            if (player->userId != clipPlayer->userId) {
                app_.SayPrivate(clipPlayer, "Your audio was stopped by " + player->name + ".");
            }
        }
    }

    if (stoppedCount > 0) {
        app_.SayPrivate(player, "Stopped " + std::to_string(stoppedCount) +
            (stoppedCount == 1 ? " audio clip." : " audio clips."));
    } else if (extra.empty()) {
        app_.SayPrivate(player, "No audio clips matched your request. Use '!stop playername' to target specific player.");
    }
}

size_t AudioManager::StopAll() {
    ClearQueue();
    auto clips = SnapshotClips();
    size_t count = clips.size();
    Logger::Instance().Info("AudioManager", "Force stopping all " + std::to_string(count) + " audio clips.");
    for (auto& clip : clips) {
        clip->Stop();
        if (clip->GetPlayer()) {
            app_.SayPrivate(clip->GetPlayer(), "All audio has been force-stopped by admin.");
        }
    }
    std::lock_guard<std::mutex> lock(clipsMutex_);
    audioClips_.clear();
    return count;
}

std::shared_ptr<AudioClip> AudioManager::CreateClip(const std::shared_ptr<Player>& player,
                                                    const std::string& uri,
                                                    const std::string& displayTitle) {
    int level = player->admin.level;
    int disabled = app_.DisabledLevel();
    if (disabled > 0 && disabled > level) {
        app_.SayPrivate(player, "VoxRelay is currently disabled!");
        return nullptr;
    }

    if (!antiSpam_.CheckAntiSpam(player)) {
        return nullptr;
    }

    if (!CheckLimits(player)) {
        return nullptr;
    }

    AudioFxSettings currentFx = GetFx();
    auto audioPlayer = std::make_shared<FFmpegAudioPlayer>(app_, currentFx);
    auto clip = std::make_shared<AudioClip>(player, uri, audioPlayer, app_);
    clip->InitCallbacks();

    {
        std::lock_guard<std::mutex> lock(clipsMutex_);
        audioClips_.push_back(clip);
    }

    std::string title = displayTitle;
    if (title.empty()) {
        title = std::filesystem::path(uri).filename().string();
        if (title.empty()) title = uri;
    }
    RecordHistory(title, uri, player->name);
    app_.GetActivityLogger().LogAudioPlay(
        app_.CurrentMap(), player->name, player->uniqueId, player->userId, title, uri);
    AnnounceNowPlayingHud(title, player->name);

    const AudioClip* rawClip = clip.get();
    audioPlayer->AddStopCallback([this, rawClip]() {
        RemoveClip(rawClip);
        TryPlayNextQueued();
    });

    int immunity = static_cast<int>(app_.GetConfig().Get("AntiSpam").Get("ImmunityLevel").AsInt(4));
    if (level < immunity) {
        audioPlayer->AddPlayCallback([this, rawClip]() { antiSpam_.OnPlay(rawClip); });
        audioPlayer->AddStopCallback([this, rawClip]() { antiSpam_.OnStop(rawClip); });
        audioPlayer->AddUpdateCallback([this, rawClip](double o, double n) {
            antiSpam_.OnUpdate(SnapshotClips(), rawClip, o, n);
        });
    }

    audioPlayer->AddPlayCallback([this, rawClip]() { advertiser_.OnPlay(rawClip); });
    audioPlayer->AddStopCallback([this, rawClip]() { advertiser_.OnStop(rawClip); });
    audioPlayer->AddUpdateCallback([this, rawClip](double o, double n) {
        advertiser_.OnUpdate(rawClip, o, n);
    });

    return clip;
}

void AudioManager::OnDisconnect(const std::shared_ptr<Player>& player) {
    if (!player) return;
    auto clips = SnapshotClips();
    for (auto& clip : clips) {
        if (clip->GetPlayer() && clip->GetPlayer()->uniqueId == player->uniqueId) {
            clip->Stop();
        }
    }
}

size_t AudioManager::ActiveClipCount() const {
    std::lock_guard<std::mutex> lock(clipsMutex_);
    return audioClips_.size();
}

std::vector<ActiveClipInfo> AudioManager::ActiveClipsInfo() const {
    std::lock_guard<std::mutex> lock(clipsMutex_);
    std::vector<ActiveClipInfo> out;
    out.reserve(audioClips_.size());
    for (const auto& c : audioClips_) {
        if (!c) continue;
        ActiveClipInfo info;
        info.uri = c->Uri();
        if (c->GetPlayer()) {
            info.playerName = c->GetPlayer()->name;
            info.userId = c->GetPlayer()->userId;
        }
        if (c->GetAudioPlayer()) {
            info.position = c->GetAudioPlayer()->Position();
        }
        out.push_back(std::move(info));
    }
    return out;
}

size_t AudioManager::Enqueue(const std::shared_ptr<Player>& player,
                             const std::string& uri,
                             const std::string& title,
                             std::optional<int> seekSeconds) {
    bool playImmediately = (ActiveClipCount() == 0);
    if (playImmediately) {
        auto clip = CreateClip(player, uri, title);
        if (clip) {
            clip->Play(seekSeconds);
        }
        return 0;
    }

    std::lock_guard<std::mutex> lock(queueMutex_);
    queue_.push_back(QueuedTrack{player, uri, title, seekSeconds});
    return queue_.size();
}

bool AudioManager::SkipCurrent() {
    auto clips = SnapshotClips();
    if (clips.empty()) return false;
    clips.front()->Stop();
    return true;
}

size_t AudioManager::ClearQueue() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    size_t n = queue_.size();
    queue_.clear();
    return n;
}

std::vector<QueuedTrack> AudioManager::QueueSnapshot() const {
    std::lock_guard<std::mutex> lock(queueMutex_);
    return std::vector<QueuedTrack>(queue_.begin(), queue_.end());
}

void AudioManager::TryPlayNextQueued() {
    if (ActiveClipCount() > 0) return;

    QueuedTrack next;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        if (queue_.empty()) return;
        next = std::move(queue_.front());
        queue_.pop_front();
    }

    std::thread([this, next = std::move(next)]() {
        auto clip = CreateClip(next.player, next.uri, next.title);
        if (clip) {
            app_.SayChat("Now playing from queue: " + next.title);
            clip->Play(next.seekSeconds);
        }
    }).detach();
}

AudioFxSettings AudioManager::GetFx() const {
    std::lock_guard<std::mutex> lock(fxMutex_);
    return fx_;
}

void AudioManager::SetFx(const AudioFxSettings& fx) {
    std::lock_guard<std::mutex> lock(fxMutex_);
    fx_ = fx;
}

void AudioManager::RecordHistory(const std::string& title, const std::string& uri, const std::string& playerName) {
    std::lock_guard<std::mutex> lock(historyMutex_);
    history_.push_front(HistoryEntry{title, uri, playerName});
    if (history_.size() > kMaxHistory) {
        history_.pop_back();
    }
}

std::vector<HistoryEntry> AudioManager::RecentHistory(size_t maxCount) const {
    std::lock_guard<std::mutex> lock(historyMutex_);
    size_t n = std::min(maxCount, history_.size());
    return std::vector<HistoryEntry>(history_.begin(), history_.begin() + static_cast<ptrdiff_t>(n));
}

std::optional<HistoryEntry> AudioManager::LastPlayed() const {
    std::lock_guard<std::mutex> lock(historyMutex_);
    if (history_.empty()) return std::nullopt;
    return history_.front();
}

void AudioManager::ClearHistory() {
    std::lock_guard<std::mutex> lock(historyMutex_);
    history_.clear();
}

void AudioManager::AnnounceNowPlayingHud(const std::string& title, const std::string& playerName) {
    std::string mode = Utils::ToLower(app_.GetConfig().Get("Hud").Get("NowPlayingMode").AsString("off"));
    if (mode == "off" || mode.empty()) return;

    std::string msg = "[VoxRelay] Playing: " + title + " (by " + playerName + ")";
    std::thread([this, mode, msg]() {
        if (mode == "center") {
            app_.GetSourceModAPI().PrintCenterTextAll(msg);
        } else if (mode == "hint") {
            app_.GetSourceModAPI().PrintHintTextToAll(msg);
        }
    }).detach();
}

std::vector<std::shared_ptr<AudioClip>> AudioManager::SnapshotClips() const {
    std::lock_guard<std::mutex> lock(clipsMutex_);
    return audioClips_;
}

void AudioManager::RemoveClip(const AudioClip* clip) {
    std::lock_guard<std::mutex> lock(clipsMutex_);
    audioClips_.erase(
        std::remove_if(audioClips_.begin(), audioClips_.end(),
                       [clip](const std::shared_ptr<AudioClip>& c) { return c.get() == clip; }),
        audioClips_.end());
}

}
