#pragma once

#include "audio/AudioClip.hpp"

#include <mutex>
#include <unordered_map>

namespace voxrelay {

class VoxRelay;

class Advertiser {
public:
    explicit Advertiser(VoxRelay& app);

    void OnPlay(const AudioClip* clip);
    void OnStop(const AudioClip* clip);
    void OnUpdate(const AudioClip* clip, double oldPos, double newPos);

private:
    struct ClipRecord {
        double timestamp = 0.0;
        double duration = 0.0;
        bool dominant = false;
        bool active = false;
    };

    void Think(double delta);

    VoxRelay& app_;
    std::mutex mutex_;
    std::unordered_map<const AudioClip*, ClipRecord> lastClips_;
    int adStop_ = 0;
    double nextAdStop_ = 0.0;
};

}
