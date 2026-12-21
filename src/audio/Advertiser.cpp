#include "audio/Advertiser.hpp"
#include "app/VoxRelay.hpp"
#include "core/Utils.hpp"

#include <cmath>

namespace voxrelay {

Advertiser::Advertiser(VoxRelay& app) : app_(app) {}

void Advertiser::Think(double delta) {
    const Json& cfg = app_.GetConfig().Get("Advertiser");
    double maxSpan = cfg.Get("MaxSpan").AsDouble(30.0);
    int adStopInterval = static_cast<int>(cfg.Get("AdStop").AsInt(10));
    if (adStopInterval <= 0) return;

    double now = Utils::MonotonicSeconds();
    double duration = 0.0;

    for (auto it = lastClips_.begin(); it != lastClips_.end(); ) {
        auto& rec = it->second;
        if (rec.timestamp <= 0.0) {
            ++it;
            continue;
        }
        if (rec.timestamp + rec.duration + maxSpan < now) {
            if (!rec.active) {
                it = lastClips_.erase(it);
                continue;
            }
            ++it;
            continue;
        }
        duration += rec.duration;
        ++it;
    }

    nextAdStop_ -= delta;
    int ceilDur = static_cast<int>(std::ceil(duration));
    if (ceilDur > adStop_ && nextAdStop_ <= 0.0 && (ceilDur % adStopInterval) == 0) {
        app_.SayChat("Hint: Type {darkred}!stop{default} to stop all currently playing sounds.");
        adStop_ = ceilDur;
        nextAdStop_ = 0.0;
    } else if (ceilDur < adStop_) {
        adStop_ = 0;
        nextAdStop_ = static_cast<double>(adStopInterval) / 2.0;
    }
}

void Advertiser::OnPlay(const AudioClip* clip) {
    std::lock_guard<std::mutex> lock(mutex_);
    bool hasDominant = false;
    for (const auto& kv : lastClips_) {
        if (kv.second.dominant) {
            hasDominant = true;
            break;
        }
    }
    ClipRecord rec;
    rec.timestamp = Utils::MonotonicSeconds();
    rec.duration = 0.0;
    rec.dominant = !hasDominant;
    rec.active = true;
    lastClips_[clip] = rec;
}

void Advertiser::OnStop(const AudioClip* clip) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = lastClips_.find(clip);
    if (it == lastClips_.end()) return;
    it->second.active = false;
    if (it->second.dominant) {
        for (auto& kv : lastClips_) {
            if (kv.second.active) {
                kv.second.dominant = true;
                break;
            }
        }
    }
    it->second.dominant = false;
}

void Advertiser::OnUpdate(const AudioClip* clip, double oldPos, double newPos) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = lastClips_.find(clip);
    if (it == lastClips_.end() || !it->second.dominant) return;
    double delta = newPos - oldPos;
    it->second.duration += delta;
    Think(delta);
}

}
