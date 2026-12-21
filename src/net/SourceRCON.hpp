#pragma once

#include "net/Socket.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

namespace voxrelay {

class SourceRCONServer {
public:
    using ExecCallback = std::function<void(const std::string& command)>;

    SourceRCONServer(const std::string& host,
                     uint16_t port,
                     const std::string& password,
                     const std::string& welcomeMessage,
                     ExecCallback onExec);
    ~SourceRCONServer();

    bool Start();
    void Stop();

private:
    void AcceptLoop();
    void HandlePeer(TcpSocket peerSock, std::string peerAddr);
    static void SendPacket(TcpSocket& sock, int32_t id, int32_t type, const std::string& body);

    std::string host_;
    uint16_t port_;
    std::string password_;
    std::string welcomeMessage_;
    ExecCallback onExec_;

    TcpSocket listenSock_;
    std::atomic<bool> running_{false};
    std::thread acceptThread_;
};

}
