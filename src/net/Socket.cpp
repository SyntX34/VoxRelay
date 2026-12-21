#include "net/Socket.hpp"

#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace voxrelay {

namespace {
#ifdef _WIN32
constexpr intptr_t kInvalidSocket = static_cast<intptr_t>(INVALID_SOCKET);
#else
constexpr intptr_t kInvalidSocket = -1;
#endif
}

bool SocketRuntime::Init() {
#ifdef _WIN32
    WSADATA wsa{};
    return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
#else
    return true;
#endif
}

void SocketRuntime::Cleanup() {
#ifdef _WIN32
    WSACleanup();
#endif
}

TcpSocket::TcpSocket() : fd_(kInvalidSocket) {}
TcpSocket::TcpSocket(intptr_t nativeHandle) : fd_(nativeHandle) {}

TcpSocket::~TcpSocket() {
    Close();
}

TcpSocket::TcpSocket(TcpSocket&& other) noexcept : fd_(other.fd_) {
    other.fd_ = kInvalidSocket;
}

TcpSocket& TcpSocket::operator=(TcpSocket&& other) noexcept {
    if (this != &other) {
        Close();
        fd_ = other.fd_;
        other.fd_ = kInvalidSocket;
    }
    return *this;
}

bool TcpSocket::IsValid() const {
    return fd_ != kInvalidSocket;
}

bool TcpSocket::Connect(const std::string& host, uint16_t port, int timeoutMs) {
    Close();
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* result = nullptr;
    std::string portStr = std::to_string(port);
    if (getaddrinfo(host.c_str(), portStr.c_str(), &hints, &result) != 0 || !result) {
        return false;
    }

    bool connected = false;
    for (addrinfo* rp = result; rp != nullptr; rp = rp->ai_next) {
#ifdef _WIN32
        SOCKET s = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (s == INVALID_SOCKET) continue;
        u_long mode = 1;
        ioctlsocket(s, FIONBIO, &mode);
        int rc = connect(s, rp->ai_addr, static_cast<int>(rp->ai_addrlen));
        if (rc == 0) {
            mode = 0;
            ioctlsocket(s, FIONBIO, &mode);
            fd_ = static_cast<intptr_t>(s);
            connected = true;
            break;
        }
        if (WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set wfds;
            FD_ZERO(&wfds);
            FD_SET(s, &wfds);
            timeval tv{};
            tv.tv_sec = timeoutMs / 1000;
            tv.tv_usec = (timeoutMs % 1000) * 1000;
            if (select(0, nullptr, &wfds, nullptr, &tv) > 0) {
                int soErr = 0;
                int len = sizeof(soErr);
                if (getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &len) == 0 && soErr == 0) {
                    mode = 0;
                    ioctlsocket(s, FIONBIO, &mode);
                    fd_ = static_cast<intptr_t>(s);
                    connected = true;
                    break;
                }
            }
        }
        closesocket(s);
#else
        int s = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (s < 0) continue;
        int flags = fcntl(s, F_GETFL, 0);
        fcntl(s, F_SETFL, flags | O_NONBLOCK);
        int rc = connect(s, rp->ai_addr, rp->ai_addrlen);
        if (rc == 0) {
            fcntl(s, F_SETFL, flags);
            fd_ = s;
            connected = true;
            break;
        }
        if (errno == EINPROGRESS) {
            fd_set wfds;
            FD_ZERO(&wfds);
            FD_SET(s, &wfds);
            timeval tv{};
            tv.tv_sec = timeoutMs / 1000;
            tv.tv_usec = (timeoutMs % 1000) * 1000;
            if (select(s + 1, nullptr, &wfds, nullptr, &tv) > 0) {
                int soErr = 0;
                socklen_t len = sizeof(soErr);
                if (getsockopt(s, SOL_SOCKET, SO_ERROR, &soErr, &len) == 0 && soErr == 0) {
                    fcntl(s, F_SETFL, flags);
                    fd_ = s;
                    connected = true;
                    break;
                }
            }
        }
        close(s);
#endif
    }

    freeaddrinfo(result);
    return connected;
}

bool TcpSocket::BindAndListen(const std::string& host, uint16_t port, int backlog) {
    Close();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    addrinfo* result = nullptr;
    std::string portStr = std::to_string(port);
    if (getaddrinfo(host.empty() ? nullptr : host.c_str(), portStr.c_str(), &hints, &result) != 0 || !result) {
        return false;
    }

    bool ok = false;
    for (addrinfo* rp = result; rp != nullptr; rp = rp->ai_next) {
#ifdef _WIN32
        SOCKET s = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (s == INVALID_SOCKET) continue;
        BOOL opt = TRUE;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
        if (bind(s, rp->ai_addr, static_cast<int>(rp->ai_addrlen)) == 0 && listen(s, backlog) == 0) {
            fd_ = static_cast<intptr_t>(s);
            ok = true;
            break;
        }
        closesocket(s);
#else
        int s = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (s < 0) continue;
        int opt = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        if (bind(s, rp->ai_addr, rp->ai_addrlen) == 0 && listen(s, backlog) == 0) {
            fd_ = s;
            ok = true;
            break;
        }
        close(s);
#endif
    }
    freeaddrinfo(result);
    return ok;
}

TcpSocket TcpSocket::Accept(std::string& peerAddr) {
    if (!IsValid()) return TcpSocket();
    sockaddr_storage addr{};
#ifdef _WIN32
    int addrLen = sizeof(addr);
    SOCKET client = accept(static_cast<SOCKET>(fd_), reinterpret_cast<sockaddr*>(&addr), &addrLen);
    if (client == INVALID_SOCKET) return TcpSocket();
#else
    socklen_t addrLen = sizeof(addr);
    int client = accept(static_cast<int>(fd_), reinterpret_cast<sockaddr*>(&addr), &addrLen);
    if (client < 0) return TcpSocket();
#endif
    char hostBuf[INET6_ADDRSTRLEN] = {};
    uint16_t peerPort = 0;
    if (addr.ss_family == AF_INET) {
        auto* sin = reinterpret_cast<sockaddr_in*>(&addr);
        inet_ntop(AF_INET, &sin->sin_addr, hostBuf, sizeof(hostBuf));
        peerPort = ntohs(sin->sin_port);
    } else if (addr.ss_family == AF_INET6) {
        auto* sin6 = reinterpret_cast<sockaddr_in6*>(&addr);
        inet_ntop(AF_INET6, &sin6->sin6_addr, hostBuf, sizeof(hostBuf));
        peerPort = ntohs(sin6->sin6_port);
    }
    peerAddr = std::string(hostBuf) + ":" + std::to_string(peerPort);
    return TcpSocket(static_cast<intptr_t>(client));
}

bool TcpSocket::SendAll(const void* data, size_t len) {
    if (!IsValid()) return false;
    const char* ptr = static_cast<const char*>(data);
    size_t remaining = len;
    while (remaining > 0) {
#ifdef _WIN32
        int sent = send(static_cast<SOCKET>(fd_), ptr, static_cast<int>(remaining), 0);
#else
        ssize_t sent = send(static_cast<int>(fd_), ptr, remaining, MSG_NOSIGNAL);
#endif
        if (sent <= 0) return false;
        ptr += sent;
        remaining -= static_cast<size_t>(sent);
    }
    return true;
}

ptrdiff_t TcpSocket::Recv(void* buffer, size_t maxLen) {
    if (!IsValid()) return -1;
#ifdef _WIN32
    return recv(static_cast<SOCKET>(fd_), static_cast<char*>(buffer), static_cast<int>(maxLen), 0);
#else
    return recv(static_cast<int>(fd_), buffer, maxLen, 0);
#endif
}

void TcpSocket::SetLingerAbort() {
    if (!IsValid()) return;
    linger lg{};
    lg.l_onoff = 1;
    lg.l_linger = 0;
#ifdef _WIN32
    setsockopt(static_cast<SOCKET>(fd_), SOL_SOCKET, SO_LINGER,
               reinterpret_cast<const char*>(&lg), sizeof(lg));
#else
    setsockopt(static_cast<int>(fd_), SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
#endif
}

void TcpSocket::Close() {
    if (!IsValid()) return;
#ifdef _WIN32
    shutdown(static_cast<SOCKET>(fd_), SD_BOTH);
    closesocket(static_cast<SOCKET>(fd_));
#else
    shutdown(static_cast<int>(fd_), SHUT_RDWR);
    close(static_cast<int>(fd_));
#endif
    fd_ = kInvalidSocket;
}

}
