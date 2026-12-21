#pragma once

#include "core/Json.hpp"
#include "net/Socket.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace voxrelay {

class AsyncClient {
public:
    using PublishCallback = std::function<void(const Json&)>;
    using DisconnectCallback = std::function<void(const std::string&)>;

    AsyncClient(const std::string& host, uint16_t port, int reconnectDelayMs = 1000);
    ~AsyncClient();

    void SetOnPublish(PublishCallback cb);
    void SetOnDisconnect(DisconnectCallback cb);

    bool ConnectBlocking(const std::atomic<bool>& stopFlag);
    void Disconnect();
    bool IsConnected() const { return connected_.load(); }

    std::optional<Json> Send(const Json& payload);

private:
    void ReadLoop();
    void HandlePacket(const std::string& chunk);

    std::string host_;
    uint16_t port_;
    int reconnectDelayMs_;

    TcpSocket socket_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> stopping_{false};
    std::thread readerThread_;

    std::mutex sendMutex_;
    std::mutex respMutex_;
    std::condition_variable respCv_;
    bool waitingResp_ = false;
    std::optional<Json> pendingResp_;

    PublishCallback onPublish_;
    DisconnectCallback onDisconnect_;
};

}
