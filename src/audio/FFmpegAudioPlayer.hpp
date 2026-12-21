#pragma once

#include "core/Process.hpp"
#include "net/Socket.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace voxrelay {

class VoxRelay;

struct AudioFxSettings {
    double volume = 1.0;
    double pitch = 1.0;
    double speed = 1.0;
    double bassBoostDb = 0.0;
};

class FFmpegAudioPlayer : public std::enable_shared_from_this<FFmpegAudioPlayer> {
public:
    using VoidCallback = std::function<void()>;
    using UpdateCallback = std::function<void(double oldPos, double newPos)>;

    explicit FFmpegAudioPlayer(VoxRelay& app, const AudioFxSettings& fx = {});
    ~FFmpegAudioPlayer();

    bool PlayURI(const std::string& uri,
                 std::optional<int> position = std::nullopt,
                 const std::vector<std::string>& extraArgs = {});
    bool Stop(bool force = true);

    void AddPlayCallback(VoidCallback cb);
    void AddStopCallback(VoidCallback cb);
    void AddUpdateCallback(UpdateCallback cb);

    bool IsPlaying() const { return playing_.load(); }
    double Position() const { return position_.load(); }
    const std::string& Uri() const { return uri_; }

private:
    void StreamWorker(std::vector<std::string> curlCmd, std::vector<std::string> ffmpegCmd);
    void UpdaterWorker();
    void EmitPlay();
    void EmitStop();
    void EmitUpdate(double oldPos, double newPos);

    VoxRelay& app_;
    std::string host_;
    uint16_t port_ = 27019;
    double sampleRate_ = 22050.0;
    int channels_ = 1;
    double volume_ = 1.0;
    double pitch_ = 1.0;
    double speed_ = 1.0;
    double bassBoostDb_ = 0.0;
    std::string proxy_;
    size_t bufferSize_ = 65536;
    int updaterIntervalMs_ = 100;

    std::atomic<bool> playing_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<double> position_{0.0};
    std::atomic<double> streamedSeconds_{0.0};
    std::atomic<double> startedAt_{0.0};
    std::atomic<bool> streamEnded_{false};
    std::string uri_;

    std::mutex procMutex_;
    std::unique_ptr<ChildProcess> ffmpegProc_;
    std::unique_ptr<ChildProcess> curlProc_;
    TcpSocket voiceSock_;

    std::mutex cbMutex_;
    std::vector<VoidCallback> playCallbacks_;
    std::vector<VoidCallback> stopCallbacks_;
    std::vector<UpdateCallback> updateCallbacks_;
};

}
