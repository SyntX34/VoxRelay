#include "net/AsyncClient.hpp"
#include "core/Logger.hpp"

#include <chrono>

namespace voxrelay {

AsyncClient::AsyncClient(const std::string& host, uint16_t port, int reconnectDelayMs)
    : host_(host), port_(port), reconnectDelayMs_(reconnectDelayMs) {}

AsyncClient::~AsyncClient() {
    Disconnect();
}

void AsyncClient::SetOnPublish(PublishCallback cb) {
    onPublish_ = std::move(cb);
}

void AsyncClient::SetOnDisconnect(DisconnectCallback cb) {
    onDisconnect_ = std::move(cb);
}

bool AsyncClient::ConnectBlocking(const std::atomic<bool>& stopFlag) {
    stopping_ = false;
    while (!stopFlag.load()) {
        Logger::Instance().Warning("AsyncClient", "Connecting to SMAPIServer " + host_ + ":" + std::to_string(port_) + "...");
        if (socket_.Connect(host_, port_, 3000)) {
            connected_ = true;
            if (readerThread_.joinable()) {
                readerThread_.join();
            }
            readerThread_ = std::thread(&AsyncClient::ReadLoop, this);
            Logger::Instance().Info("AsyncClient", "Connected to SMAPIServer");
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(reconnectDelayMs_));
    }
    return false;
}

void AsyncClient::Disconnect() {
    stopping_ = true;
    connected_ = false;
    socket_.Close();
    {
        std::lock_guard<std::mutex> lock(respMutex_);
        waitingResp_ = false;
        pendingResp_.reset();
    }
    respCv_.notify_all();
    if (readerThread_.joinable() && readerThread_.get_id() != std::this_thread::get_id()) {
        readerThread_.join();
    }
}

void AsyncClient::ReadLoop() {
    std::string buffer;
    char tmp[8192];

    while (!stopping_.load() && connected_.load()) {
        ptrdiff_t n = socket_.Recv(tmp, sizeof(tmp));
        if (n <= 0) {
            break;
        }
        buffer.append(tmp, static_cast<size_t>(n));

        size_t pos = 0;
        while (true) {
            size_t nul = buffer.find('\0', pos);
            if (nul == std::string::npos) break;
            std::string chunk = buffer.substr(pos, nul - pos);
            pos = nul + 1;
            if (!chunk.empty()) {
                HandlePacket(chunk);
            }
        }
        if (pos > 0) {
            buffer.erase(0, pos);
        }
    }

    connected_ = false;
    {
        std::lock_guard<std::mutex> lock(respMutex_);
        waitingResp_ = false;
        pendingResp_.reset();
    }
    respCv_.notify_all();

    if (!stopping_.load() && onDisconnect_) {
        onDisconnect_("Connection closed");
    }
}

void AsyncClient::HandlePacket(const std::string& chunk) {
    Json obj;
    try {
        obj = Json::Parse(chunk);
    } catch (...) {
        Logger::Instance().Warning("AsyncClient", "Unable to decode data as JSON, skipping");
        return;
    }

    if (obj.IsObject() && obj.Get("method").AsString() == "publish") {
        if (onPublish_) {
            onPublish_(obj);
        }
        return;
    }

    {
        std::lock_guard<std::mutex> lock(respMutex_);
        if (waitingResp_) {
            pendingResp_ = std::move(obj);
            waitingResp_ = false;
        }
    }
    respCv_.notify_one();
}

std::optional<Json> AsyncClient::Send(const Json& payload) {
    if (!connected_.load()) return std::nullopt;

    std::string serialized = payload.Dump(-1);
    std::lock_guard<std::mutex> sendLock(sendMutex_);
    if (!connected_.load()) return std::nullopt;

    {
        std::lock_guard<std::mutex> respLock(respMutex_);
        waitingResp_ = true;
        pendingResp_.reset();
    }

    if (!socket_.SendAll(serialized.data(), serialized.size())) {
        std::lock_guard<std::mutex> respLock(respMutex_);
        waitingResp_ = false;
        return std::nullopt;
    }

    std::unique_lock<std::mutex> respLock(respMutex_);
    respCv_.wait_for(respLock, std::chrono::seconds(10), [this]() {
        return !waitingResp_ || !connected_.load();
    });
    auto res = std::move(pendingResp_);
    pendingResp_.reset();
    waitingResp_ = false;
    return res;
}

}
