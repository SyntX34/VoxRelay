#pragma once

#include "audio/Advertiser.hpp"
#include "audio/AntiSpam.hpp"
#include "audio/AudioClip.hpp"
#include "audio/FFmpegAudioPlayer.hpp"
#include "game/Player.hpp"

#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace voxrelay {

class VoxRelay;

struct QueuedTrack {
    std::shared_ptr<Player> player;
    std::string uri;
    std::string title;
    std::optional<int> seekSeconds;
};

struct HistoryEntry {
    std::string title;
    std::string uri;
    std::string playerName;
};

struct ActiveClipInfo {
    std::string uri;
    std::string playerName;
    int userId = 0;
    double position = 0.0;
};

class AudioManager {
public:
    explicit AudioManager(VoxRelay& app);

    bool CheckLimits(const std::shared_ptr<Player>& player);
    void Stop(const std::shared_ptr<Player>& player, const std::string& extra);
    size_t StopAll();
    std::shared_ptr<AudioClip> CreateClip(const std::shared_ptr<Player>& player,
                                          const std::string& uri,
                                          const std::string& displayTitle = "");
    void OnDisconnect(const std::shared_ptr<Player>& player);
    size_t ActiveClipCount() const;
    std::vector<ActiveClipInfo> ActiveClipsInfo() const;

    /* Queue management */
    size_t Enqueue(const std::shared_ptr<Player>& player,
                   const std::string& uri,
                   const std::string& title,
                   std::optional<int> seekSeconds = std::nullopt);
    bool SkipCurrent();
    size_t ClearQueue();
    std::vector<QueuedTrack> QueueSnapshot() const;

    /* Audio FX controls */
    AudioFxSettings GetFx() const;
    void SetFx(const AudioFxSettings& fx);

    /* Playback history */
    std::vector<HistoryEntry> RecentHistory(size_t maxCount = 20) const;
    std::optional<HistoryEntry> LastPlayed() const;
    void ClearHistory();

private:
    std::vector<std::shared_ptr<AudioClip>> SnapshotClips() const;
    void RemoveClip(const AudioClip* clip);
    void TryPlayNextQueued();
    void RecordHistory(const std::string& title, const std::string& uri, const std::string& playerName);
    void AnnounceNowPlayingHud(const std::string& title, const std::string& playerName);

    VoxRelay& app_;
    AntiSpam antiSpam_;
    Advertiser advertiser_;

    mutable std::mutex clipsMutex_;
    std::vector<std::shared_ptr<AudioClip>> audioClips_;

    mutable std::mutex queueMutex_;
    std::deque<QueuedTrack> queue_;

    mutable std::mutex fxMutex_;
    AudioFxSettings fx_;

    mutable std::mutex historyMutex_;
    std::deque<HistoryEntry> history_;
    static constexpr size_t kMaxHistory = 50;
};

}
