#pragma once

#include "app/VoxRelayHandler.hpp"
#include "net/Socket.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

namespace voxrelay {

class GuiServer {
public:
    GuiServer(const std::string& host, uint16_t port, VoxRelayHandler& handler);
    ~GuiServer();

    bool Start();
    void Stop();
    std::string Url() const;

private:
    void AcceptLoop();
    void HandleClient(TcpSocket client);
    std::string HandleApiRequest(const std::string& method,
                                 const std::string& path,
                                 const std::string& body,
                                 std::string& contentType,
                                 int& statusCode);
    static void SendHttp(TcpSocket& sock, int status, const std::string& contentType, const std::string& body);

    std::string host_;
    uint16_t port_;
    VoxRelayHandler& handler_;
    TcpSocket listenSock_;
    std::atomic<bool> running_{false};
    std::thread acceptThread_;
};

}
