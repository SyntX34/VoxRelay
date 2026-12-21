#include "audio/AntiSpam.hpp"
#include "app/VoxRelay.hpp"
#include "core/Utils.hpp"

#include <cmath>
#include <sstream>

namespace voxrelay {

AntiSpam::AntiSpam(VoxRelay& app) : app_(app) {}

bool AntiSpam::CheckAntiSpam(const std::shared_ptr<Player>& player) {
    const Json& cfg = app_.GetConfig().Get("AntiSpam");
    int immunity = static_cast<int>(cfg.Get("ImmunityLevel").AsInt(4));
    double now = Utils::MonotonicSeconds();

    std::lock_guard<std::mutex> lock(mutex_);
    if (disabledUntil_ > now && player->admin.level < immunity) {
        int cooldown = static_cast<int>(std::ceil(disabledUntil_ - now));
        app_.SayPrivate(player, "VoxRelay is currently on cooldown! (" + std::to_string(cooldown) + " seconds left)");
        return false;
    }
    return true;
}

void AntiSpam::SpamCheck(const std::vector<std::shared_ptr<AudioClip>>& activeClips) {
    const Json& cfg = app_.GetConfig().Get("AntiSpam");
    double maxUsageSpan = cfg.Get("MaxUsageSpan").AsDouble(60.0);
    double maxUsageTime = cfg.Get("MaxUsageTime").AsDouble(10.0);
    double punishDelay = cfg.Get("PunishDelay").AsDouble(60.0);
    int immunity = static_cast<int>(cfg.Get("ImmunityLevel").AsInt(4));

    double now = Utils::MonotonicSeconds();
    double duration = 0.0;

    for (auto it = lastClips_.begin(); it != lastClips_.end(); ) {
        auto& rec = it->second;
        if (rec.timestamp <= 0.0) {
            ++it;
            continue;
        }
        if (rec.timestamp + rec.duration + maxUsageSpan < now) {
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

    if (duration > maxUsageTime) {
        disabledUntil_ = now + punishDelay;
        std::ostringstream oss;
        oss << "Blocked voice commands for the next " << static_cast<int>(punishDelay)
            << " seconds. Used " << static_cast<int>(maxUsageTime)
            << " seconds within " << static_cast<int>(maxUsageSpan) << " seconds.";
        app_.SayChat(oss.str());

        for (const auto& clip : activeClips) {
            if (clip && clip->Level() < immunity) {
                clip->Stop();
            }
        }
        lastClips_.clear();
    }
}

void AntiSpam::OnPlay(const AudioClip* clip) {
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

void AntiSpam::OnStop(const AudioClip* clip) {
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

void AntiSpam::OnUpdate(const std::vector<std::shared_ptr<AudioClip>>& activeClips,
                        const AudioClip* clip,
                        double oldPos,
                        double newPos) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = lastClips_.find(clip);
    if (it == lastClips_.end() || !it->second.dominant) return;
    it->second.duration += (newPos - oldPos);
    SpamCheck(activeClips);
}

}
