#include "net/SourceRCON.hpp"
#include "core/Logger.hpp"

#include <cstring>
#include <vector>

namespace voxrelay {

SourceRCONServer::SourceRCONServer(const std::string& host,
                                   uint16_t port,
                                   const std::string& password,
                                   const std::string& welcomeMessage,
                                   ExecCallback onExec)
    : host_(host),
      port_(port),
      password_(password),
      welcomeMessage_(welcomeMessage),
      onExec_(std::move(onExec)) {}

SourceRCONServer::~SourceRCONServer() {
    Stop();
}

bool SourceRCONServer::Start() {
    if (!listenSock_.BindAndListen(host_, port_, 16)) {
        Logger::Instance().Error("SourceRCONServer", "Failed to bind " + host_ + ":" + std::to_string(port_));
        return false;
    }
    running_ = true;
    acceptThread_ = std::thread(&SourceRCONServer::AcceptLoop, this);
    Logger::Instance().Info("SourceRCONServer", "Listening on " + host_ + ":" + std::to_string(port_));
    return true;
}

void SourceRCONServer::Stop() {
    running_ = false;
    listenSock_.Close();
    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }
}

void SourceRCONServer::AcceptLoop() {
    while (running_.load()) {
        std::string peerAddr;
        TcpSocket peer = listenSock_.Accept(peerAddr);
        if (!peer.IsValid()) {
            if (!running_.load()) break;
            continue;
        }
        Logger::Instance().Info("SourceRCONServer", "Peer " + peerAddr + " connected");
        std::thread(&SourceRCONServer::HandlePeer, this, std::move(peer), std::move(peerAddr)).detach();
    }
}

void SourceRCONServer::SendPacket(TcpSocket& sock, int32_t id, int32_t type, const std::string& body) {
    int32_t size = static_cast<int32_t>(4 + 4 + body.size() + 2);
    std::vector<char> buf(static_cast<size_t>(size + 4), 0);
    std::memcpy(buf.data(), &size, 4);
    std::memcpy(buf.data() + 4, &id, 4);
    std::memcpy(buf.data() + 8, &type, 4);
    if (!body.empty()) {
        std::memcpy(buf.data() + 12, body.data(), body.size());
    }
    sock.SendAll(buf.data(), buf.size());
}

void SourceRCONServer::HandlePeer(TcpSocket peerSock, std::string peerAddr) {
    bool authenticated = false;
    std::vector<char> buffer;
    char tmp[1024];

    while (running_.load()) {
        ptrdiff_t n = peerSock.Recv(tmp, sizeof(tmp));
        if (n <= 0) break;
        buffer.insert(buffer.end(), tmp, tmp + n);

        while (buffer.size() >= 4) {
            int32_t pktSize = 0;
            std::memcpy(&pktSize, buffer.data(), 4);
            if (pktSize < 10 || pktSize > 65536) {
                peerSock.Close();
                break;
            }
            if (buffer.size() < static_cast<size_t>(pktSize + 4)) break;

            int32_t pktId = 0;
            int32_t pktType = 0;
            std::memcpy(&pktId, buffer.data() + 4, 4);
            std::memcpy(&pktType, buffer.data() + 8, 4);

            size_t bodyLen = static_cast<size_t>(pktSize - 10);
            std::string body(buffer.data() + 12, bodyLen);
            size_t nul = body.find('\0');
            if (nul != std::string::npos) body.resize(nul);

            buffer.erase(buffer.begin(), buffer.begin() + pktSize + 4);

            if (!authenticated) {
                if (pktType == 3) {
                    if (body == password_) {
                        authenticated = true;
                        Logger::Instance().Info("SourceRCONClient", "Authenticated from " + peerAddr);
                        SendPacket(peerSock, pktId, 0, "");
                        SendPacket(peerSock, pktId, 2, "");
                        SendPacket(peerSock, pktId, 0, welcomeMessage_);
                    } else {
                        Logger::Instance().Warning("SourceRCONClient", "Auth denied from " + peerAddr);
                        SendPacket(peerSock, pktId, 0, "");
                        SendPacket(peerSock, -1, 2, "");
                        peerSock.Close();
                        break;
                    }
                }
            } else if (pktType == 2 && !body.empty()) {
                while (!body.empty() && body.front() == '"') body.erase(0, 1);
                while (!body.empty() && body.back() == '"') body.pop_back();
                Logger::Instance().Info("SourceRCONClient", "Exec: \"" + body + "\"");
                if (onExec_) {
                    onExec_(body);
                }
            }
        }
    }

    Logger::Instance().Info("SourceRCONServer", "Peer " + peerAddr + " disconnected");
}

}
