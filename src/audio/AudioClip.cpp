#include "audio/AudioClip.hpp"
#include "app/VoxRelay.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"

#include <sstream>

namespace voxrelay {

AudioClip::AudioClip(std::shared_ptr<Player> player,
                     std::string uri,
                     std::shared_ptr<FFmpegAudioPlayer> audioPlayer,
                     VoxRelay& app)
    : app_(app),
      player_(std::move(player)),
      audioPlayer_(std::move(audioPlayer)),
      uri_(std::move(uri)),
      level_(player_ ? player_->admin.level : 0) {}

void AudioClip::InitCallbacks() {
    auto self = shared_from_this();
    audioPlayer_->AddPlayCallback([self]() { self->OnPlay(); });
    audioPlayer_->AddStopCallback([self]() { self->OnStop(); });
    audioPlayer_->AddUpdateCallback([self](double o, double n) { self->OnUpdate(o, n); });
}

bool AudioClip::Play(std::optional<int> seconds, const std::vector<std::string>& extraArgs) {
    return audioPlayer_->PlayURI(uri_, seconds, extraArgs);
}

bool AudioClip::Stop() {
    Logger::Instance().Info("AudioClip", "Stop called for " + uri_);
    return audioPlayer_->Stop(true);
}

void AudioClip::OnPlay() {
    if (!player_ || !player_->audioStorage) return;
    player_->audioStorage->uses += 1;
    player_->audioStorage->lastUse = Utils::MonotonicSeconds();
    player_->audioStorage->lastUseLength = 0.0;
}

void AudioClip::OnStop() {
    if (!player_ || !player_->audioStorage) return;

    if (audioPlayer_ && audioPlayer_->IsPlaying()) {
        double delta = audioPlayer_->Position() - lastPosition_;
        if (delta > 0.0) {
            player_->audioStorage->timeUsed += delta;
            player_->audioStorage->lastUseLength += delta;
        }
    }

    const Json& limits = app_.GetConfig().Get("AudioLimits");
    std::string lvlKey = std::to_string(level_);
    if (limits.Contains(lvlKey)) {
        const Json& lvlCfg = limits.Get(lvlKey);
        double totalTime = lvlCfg.Get("TotalTime").AsDouble(0.0);
        double maxLen = lvlCfg.Get("MaxLength").AsDouble(0.0);
        if (totalTime > 0.0 && player_->audioStorage->timeUsed >= totalTime) {
            std::ostringstream oss;
            oss << "You have used up all of your free time! (" << totalTime << " seconds)";
            app_.SayPrivate(player_, oss.str());
        } else if (maxLen > 0.0 && player_->audioStorage->lastUseLength >= maxLen) {
            std::ostringstream oss;
            oss << "Your audio clip exceeded the maximum length! (" << maxLen << " seconds)";
            app_.SayPrivate(player_, oss.str());
        }
    }
}

void AudioClip::OnUpdate(double oldPos, double newPos) {
    double delta = newPos - oldPos;
    lastPosition_ = newPos;
    if (!player_ || !player_->audioStorage) return;

    player_->audioStorage->timeUsed += delta;
    player_->audioStorage->lastUseLength += delta;

    const Json& limits = app_.GetConfig().Get("AudioLimits");
    std::string lvlKey = std::to_string(level_);
    if (!limits.Contains(lvlKey)) return;

    const Json& lvlCfg = limits.Get(lvlKey);
    double totalTime = lvlCfg.Get("TotalTime").AsDouble(0.0);
    double maxLen = lvlCfg.Get("MaxLength").AsDouble(0.0);

    if ((totalTime > 0.0 && player_->audioStorage->timeUsed >= totalTime) ||
        (maxLen > 0.0 && player_->audioStorage->lastUseLength >= maxLen)) {
        Stop();
    }
}

}
