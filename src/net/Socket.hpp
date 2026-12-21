#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace voxrelay {

class SocketRuntime {
public:
    static bool Init();
    static void Cleanup();
};

class TcpSocket {
public:
    TcpSocket();
    explicit TcpSocket(intptr_t nativeHandle);
    ~TcpSocket();

    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;
    TcpSocket(TcpSocket&& other) noexcept;
    TcpSocket& operator=(TcpSocket&& other) noexcept;

    bool IsValid() const;
    bool Connect(const std::string& host, uint16_t port, int timeoutMs = 5000);
    bool BindAndListen(const std::string& host, uint16_t port, int backlog = 16);
    TcpSocket Accept(std::string& peerAddr);

    bool SendAll(const void* data, size_t len);
    ptrdiff_t Recv(void* buffer, size_t maxLen);
    void SetLingerAbort();
    void Close();

private:
    intptr_t fd_;
};

}
