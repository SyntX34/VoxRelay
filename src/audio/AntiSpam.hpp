#pragma once

#include "audio/AudioClip.hpp"
#include "game/Player.hpp"

#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace voxrelay {

class VoxRelay;

class AntiSpam {
public:
    explicit AntiSpam(VoxRelay& app);

    bool CheckAntiSpam(const std::shared_ptr<Player>& player);
    void OnPlay(const AudioClip* clip);
    void OnStop(const AudioClip* clip);
    void OnUpdate(const std::vector<std::shared_ptr<AudioClip>>& activeClips,
                  const AudioClip* clip,
                  double oldPos,
                  double newPos);

private:
    struct ClipRecord {
        double timestamp = 0.0;
        double duration = 0.0;
        bool dominant = false;
        bool active = false;
    };

    void SpamCheck(const std::vector<std::shared_ptr<AudioClip>>& activeClips);

    VoxRelay& app_;
    std::mutex mutex_;
    std::unordered_map<const AudioClip*, ClipRecord> lastClips_;
    double disabledUntil_ = 0.0;
};

}
