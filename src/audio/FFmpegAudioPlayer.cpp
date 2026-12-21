#include "audio/FFmpegAudioPlayer.hpp"
#include "app/VoxRelay.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"

#include <chrono>
#include <filesystem>

namespace voxrelay {

namespace {
constexpr int kSampleBytes = 2;
}

FFmpegAudioPlayer::FFmpegAudioPlayer(VoxRelay& app, const AudioFxSettings& fx) : app_(app) {
    const Json& voiceCfg = app_.GetConfig().Get("VoiceServer");
    host_ = voiceCfg.Get("Host").AsString("127.0.0.1");
    port_ = static_cast<uint16_t>(voiceCfg.Get("Port").AsInt(27019));
    sampleRate_ = voiceCfg.Get("SampleRate").AsDouble(22050.0);
    channels_ = static_cast<int>(voiceCfg.Get("Channels").AsInt(1));
    volume_ = voiceCfg.Get("Volume").AsDouble(1.0) * fx.volume;
    pitch_ = fx.pitch;
    speed_ = fx.speed;
    bassBoostDb_ = fx.bassBoostDb;
    proxy_ = voiceCfg.Get("Proxy").AsString("");

    const Json& netCfg = app_.GetConfig().Get("Network");
    bufferSize_ = static_cast<size_t>(netCfg.Get("AudioBufferSize").AsInt(65536));
    updaterIntervalMs_ = static_cast<int>(netCfg.Get("UpdaterIntervalMs").AsInt(100));
}

FFmpegAudioPlayer::~FFmpegAudioPlayer() {
    Stop(true);
}

bool FFmpegAudioPlayer::PlayURI(const std::string& uri,
                                std::optional<int> position,
                                const std::vector<std::string>& extraArgs) {
    bool isLocal = false;
    bool isYtDlpPipe = false;
    std::string filePath = uri;
    if (filePath.rfind("ytdlp://", 0) == 0) {
        filePath = filePath.substr(8);
        isYtDlpPipe = true;
    } else if (filePath.rfind("file:///", 0) == 0) {
        filePath = filePath.substr(8);
        isLocal = true;
    } else if (filePath.rfind("file://", 0) == 0) {
        filePath = filePath.substr(7);
        isLocal = true;
    } else if (filePath.rfind("http://", 0) != 0 && filePath.rfind("https://", 0) != 0) {
        isLocal = true;
    }

    const Json& toolsCfg = app_.GetConfig().Get("Tools");
    std::string ffmpegBin = toolsCfg.Get("FFmpegPath").AsString("ffmpeg");
    std::string curlBin = toolsCfg.Get("CurlPath").AsString("curl");
    std::string ytDlpBin = toolsCfg.Get("YtDlpPath").AsString("yt-dlp");

    std::vector<std::string> curlCmd;
    std::vector<std::string> ffmpegCmd = {ffmpegBin, "-nostdin"};

    if (isLocal) {
        if (position.has_value() && *position > 0) {
            ffmpegCmd.push_back("-ss");
            ffmpegCmd.push_back(Utils::FormatDuration(*position));
            position_ = static_cast<double>(*position);
        }
        ffmpegCmd.push_back("-i");
        ffmpegCmd.push_back(filePath);
    } else if (isYtDlpPipe) {
        /* Exact MusicBot WARP pipe command: default yt-dlp client + node JS runtime + WARP proxy + cookies. */
        curlCmd = {
            ytDlpBin,
            "-q",
            "--no-playlist",
            "--no-warnings",
            "--no-check-certificate",
            "--no-part",
            "--buffer-size", "64K",
            "-f", "bestaudio[abr>=320]/bestaudio[ext=webm]/bestaudio[ext=m4a]/bestaudio/best",
            "-o", "-"
        };
        if (!proxy_.empty()) {
            curlCmd.push_back("--proxy");
            curlCmd.push_back(proxy_);
        }
        std::string cookies = app_.GetConfig().Get("Command").Get("YouTubeSearch").Get("parameters").Get("cookies").AsString();
        if (!cookies.empty() && std::filesystem::exists(cookies) && std::filesystem::file_size(cookies) > 100) {
            curlCmd.push_back("--cookies");
            curlCmd.push_back(cookies);
        }
        curlCmd.push_back("--js-runtimes");
        curlCmd.push_back("node");
        curlCmd.push_back(filePath);

        if (position.has_value() && *position > 0) {
            ffmpegCmd.push_back("-ss");
            ffmpegCmd.push_back(Utils::FormatDuration(*position));
            position_ = static_cast<double>(*position);
        }
        ffmpegCmd.push_back("-re");
        ffmpegCmd.push_back("-probesize");
        ffmpegCmd.push_back("65536");
        ffmpegCmd.push_back("-analyzeduration");
        ffmpegCmd.push_back("500000");
        ffmpegCmd.push_back("-i");
        ffmpegCmd.push_back("pipe:0");
    } else {
        curlCmd = {
            curlBin, "-s", "-L", "--compressed",
            "-A", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36",
            "-e", "https://www.youtube.com/"
        };
        if (!proxy_.empty()) {
            curlCmd.push_back("--proxy");
            curlCmd.push_back(proxy_);
        }
        curlCmd.push_back(uri);

        if (position.has_value() && *position > 0) {
            ffmpegCmd.push_back("-ss");
            ffmpegCmd.push_back(Utils::FormatDuration(*position));
            position_ = static_cast<double>(*position);
        }
        ffmpegCmd.push_back("-re");
        ffmpegCmd.push_back("-probesize");
        ffmpegCmd.push_back("65536");
        ffmpegCmd.push_back("-analyzeduration");
        ffmpegCmd.push_back("500000");
        ffmpegCmd.push_back("-i");
        ffmpegCmd.push_back("pipe:0");
    }

    ffmpegCmd.push_back("-vn");
    ffmpegCmd.push_back("-acodec");
    ffmpegCmd.push_back("pcm_s16le");
    ffmpegCmd.push_back("-ac");
    ffmpegCmd.push_back(std::to_string(channels_));
    ffmpegCmd.push_back("-ar");
    ffmpegCmd.push_back(std::to_string(static_cast<int>(sampleRate_)));

    std::string filterChain = "volume=" + std::to_string(volume_);
    if (pitch_ != 1.0 && pitch_ >= 0.5 && pitch_ <= 2.0) {
        int pitchedRate = static_cast<int>(sampleRate_ * pitch_);
        filterChain += ",asetrate=" + std::to_string(pitchedRate) +
                       ",aresample=" + std::to_string(static_cast<int>(sampleRate_));
    }
    if (speed_ != 1.0 && speed_ >= 0.5 && speed_ <= 2.0) {
        filterChain += ",atempo=" + std::to_string(speed_);
    }
    if (bassBoostDb_ > 0.0 && bassBoostDb_ <= 25.0) {
        filterChain += ",bass=g=" + std::to_string(bassBoostDb_);
    }

    ffmpegCmd.push_back("-filter:a");
    ffmpegCmd.push_back(filterChain);
    ffmpegCmd.push_back("-f");
    ffmpegCmd.push_back("s16le");

    const Json& cfgExtra = toolsCfg.Get("ExtraFFmpegArgs");
    if (cfgExtra.IsArray()) {
        for (const auto& a : cfgExtra.AsArray()) {
            if (a.IsString()) ffmpegCmd.push_back(a.AsString());
        }
    }
    for (const auto& a : extraArgs) {
        ffmpegCmd.push_back(a);
    }
    ffmpegCmd.push_back("-");

    uri_ = uri;
    playing_ = true;
    stopping_ = false;
    streamEnded_ = false;
    streamedSeconds_ = 0.0;
    startedAt_ = 0.0;

    Logger::Instance().Info("FFmpegAudioPlayer", "Playing " + uri_);

    auto self = shared_from_this();
    std::thread([self, curlCmd = std::move(curlCmd), ffmpegCmd = std::move(ffmpegCmd)]() mutable {
        self->StreamWorker(std::move(curlCmd), std::move(ffmpegCmd));
    }).detach();
    return true;
}

bool FFmpegAudioPlayer::Stop(bool force) {
    bool expected = true;
    if (!playing_.compare_exchange_strong(expected, false)) {
        return false;
    }
    stopping_ = true;
    Logger::Instance().Info("FFmpegAudioPlayer", "Stopping " + uri_);

    {
        std::lock_guard<std::mutex> lock(procMutex_);
        if (ffmpegProc_) {
            ffmpegProc_->Terminate();
        }
        if (curlProc_) {
            curlProc_->Terminate();
        }
        if (force && voiceSock_.IsValid()) {
            voiceSock_.SetLingerAbort();
        }
        voiceSock_.Close();
    }

    EmitStop();
    return true;
}

void FFmpegAudioPlayer::AddPlayCallback(VoidCallback cb) {
    std::lock_guard<std::mutex> lock(cbMutex_);
    playCallbacks_.push_back(std::move(cb));
}

void FFmpegAudioPlayer::AddStopCallback(VoidCallback cb) {
    std::lock_guard<std::mutex> lock(cbMutex_);
    stopCallbacks_.push_back(std::move(cb));
}

void FFmpegAudioPlayer::AddUpdateCallback(UpdateCallback cb) {
    std::lock_guard<std::mutex> lock(cbMutex_);
    updateCallbacks_.push_back(std::move(cb));
}

void FFmpegAudioPlayer::EmitPlay() {
    std::vector<VoidCallback> cbs;
    {
        std::lock_guard<std::mutex> lock(cbMutex_);
        cbs = playCallbacks_;
    }
    for (const auto& cb : cbs) {
        try { cb(); } catch (...) {}
    }
}

void FFmpegAudioPlayer::EmitStop() {
    std::vector<VoidCallback> cbs;
    {
        std::lock_guard<std::mutex> lock(cbMutex_);
        cbs = std::move(stopCallbacks_);
        playCallbacks_.clear();
        updateCallbacks_.clear();
    }
    for (const auto& cb : cbs) {
        try { cb(); } catch (...) {}
    }
}

void FFmpegAudioPlayer::EmitUpdate(double oldPos, double newPos) {
    std::vector<UpdateCallback> cbs;
    {
        std::lock_guard<std::mutex> lock(cbMutex_);
        cbs = updateCallbacks_;
    }
    for (const auto& cb : cbs) {
        try { cb(oldPos, newPos); } catch (...) {}
    }
}

void FFmpegAudioPlayer::UpdaterWorker() {
    double lastElapsed = 0.0;
    while (playing_.load()) {
        double started = startedAt_.load();
        double elapsed = started > 0.0 ? (Utils::MonotonicSeconds() - started) : 0.0;
        double total = streamedSeconds_.load();
        if (elapsed > total) elapsed = total;

        position_ = elapsed;
        EmitUpdate(lastElapsed, elapsed);

        if (elapsed >= total && streamEnded_.load()) {
            Stop(false);
            return;
        }
        lastElapsed = elapsed;
        std::this_thread::sleep_for(std::chrono::milliseconds(updaterIntervalMs_));
    }
}

void FFmpegAudioPlayer::StreamWorker(std::vector<std::string> curlCmd, std::vector<std::string> ffmpegCmd) {
    if (!playing_.load()) return;

    {
        std::lock_guard<std::mutex> lock(procMutex_);
        if (!voiceSock_.Connect(host_, port_, 5000)) {
            Logger::Instance().Error("FFmpegAudioPlayer", "Failed to connect to VoiceServer " + host_ + ":" + std::to_string(port_));
            app_.SayChat("Error connecting to voice server.");
            Stop(true);
            return;
        }
    }

    auto ffmpeg = std::make_unique<ChildProcess>();
    bool useCurl = !curlCmd.empty();
    if (!ffmpeg->Start(ffmpegCmd, "", useCurl, true, false)) {
        Logger::Instance().Error("FFmpegAudioPlayer", "Failed to start ffmpeg");
        app_.SayChat("Error starting FFmpeg.");
        Stop(true);
        return;
    }

    std::thread pipeThread;
    if (useCurl) {
        auto curl = std::make_unique<ChildProcess>();
        if (!curl->Start(curlCmd, "", false, true, false)) {
            Logger::Instance().Error("FFmpegAudioPlayer", "Failed to start curl");
            ffmpeg->Terminate();
            Stop(true);
            return;
        }
        ChildProcess* curlRaw = curl.get();
        ChildProcess* ffmpegRaw = ffmpeg.get();
        {
            std::lock_guard<std::mutex> lock(procMutex_);
            curlProc_ = std::move(curl);
            ffmpegProc_ = std::move(ffmpeg);
        }

        pipeThread = std::thread([this, curlRaw, ffmpegRaw]() {
            std::vector<char> buf(bufferSize_);
            while (playing_.load()) {
                ptrdiff_t n = curlRaw->ReadStdout(buf.data(), buf.size());
                if (n <= 0) break;
                if (!ffmpegRaw->WriteStdin(buf.data(), static_cast<size_t>(n))) break;
            }
            ffmpegRaw->CloseStdin();
            curlRaw->Wait();
        });
    } else {
        std::lock_guard<std::mutex> lock(procMutex_);
        ffmpegProc_ = std::move(ffmpeg);
    }

    ChildProcess* ffmpegRaw = nullptr;
    {
        std::lock_guard<std::mutex> lock(procMutex_);
        ffmpegRaw = ffmpegProc_.get();
    }

    std::vector<char> buf(bufferSize_);
    bool started = false;
    auto self = shared_from_this();

    while (playing_.load() && ffmpegRaw) {
        ptrdiff_t n = ffmpegRaw->ReadStdout(buf.data(), buf.size());
        if (n <= 0) break;

        if (!voiceSock_.SendAll(buf.data(), static_cast<size_t>(n))) {
            break;
        }

        double samples = static_cast<double>(n) / static_cast<double>(kSampleBytes * channels_);
        double secs = samples / sampleRate_;
        streamedSeconds_ = streamedSeconds_.load() + secs;

        if (!started) {
            started = true;
            startedAt_ = Utils::MonotonicSeconds();
            EmitPlay();
            std::thread([self]() { self->UpdaterWorker(); }).detach();
        }
    }

    streamEnded_ = true;
    if (pipeThread.joinable()) {
        pipeThread.join();
    }
    if (ffmpegRaw) {
        ffmpegRaw->Wait();
    }
    if (streamedSeconds_.load() <= 0.0) {
        Logger::Instance().Warning("FFmpegAudioPlayer", "No audio data was streamed for " + uri_);
        Stop(true);
    }
}

}
