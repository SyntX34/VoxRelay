#pragma once

#include "audio/FFmpegAudioPlayer.hpp"
#include "game/Player.hpp"

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace voxrelay {

class VoxRelay;

class AudioClip : public std::enable_shared_from_this<AudioClip> {
public:
    AudioClip(std::shared_ptr<Player> player,
              std::string uri,
              std::shared_ptr<FFmpegAudioPlayer> audioPlayer,
              VoxRelay& app);

    void InitCallbacks();
    bool Play(std::optional<int> seconds = std::nullopt, const std::vector<std::string>& extraArgs = {});
    bool Stop();

    std::shared_ptr<Player> GetPlayer() const { return player_; }
    std::shared_ptr<FFmpegAudioPlayer> GetAudioPlayer() const { return audioPlayer_; }
    const std::string& Uri() const { return uri_; }
    int Level() const { return level_; }
    std::set<int>& StopVotes() { return stops_; }

private:
    void OnPlay();
    void OnStop();
    void OnUpdate(double oldPos, double newPos);

    VoxRelay& app_;
    std::shared_ptr<Player> player_;
    std::shared_ptr<FFmpegAudioPlayer> audioPlayer_;
    std::string uri_;
    double lastPosition_ = 0.0;
    std::set<int> stops_;
    int level_ = 0;
};

}
