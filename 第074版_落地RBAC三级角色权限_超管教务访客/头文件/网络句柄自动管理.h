#pragma once
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

class WsaGuard {
public:
    WsaGuard() : ok_(false) {
        WSADATA wsa{};
        ok_ = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    }
    ~WsaGuard() {
        if (ok_) WSACleanup();
    }
    WsaGuard(const WsaGuard&) = delete;
    WsaGuard& operator=(const WsaGuard&) = delete;
    bool ok() const { return ok_; }
private:
    bool ok_;
};

class ScopedSocket {
public:
    explicit ScopedSocket(SOCKET s = INVALID_SOCKET) : sock_(s) {}
    ~ScopedSocket() { reset(); }
    ScopedSocket(const ScopedSocket&) = delete;
    ScopedSocket& operator=(const ScopedSocket&) = delete;
    ScopedSocket(ScopedSocket&& other) noexcept : sock_(other.sock_) {
        other.sock_ = INVALID_SOCKET;
    }
    ScopedSocket& operator=(ScopedSocket&& other) noexcept {
        if (this != &other) {
            reset();
            sock_ = other.sock_;
            other.sock_ = INVALID_SOCKET;
        }
        return *this;
    }
    SOCKET get() const { return sock_; }
    bool valid() const { return sock_ != INVALID_SOCKET; }
    SOCKET release() {
        SOCKET tmp = sock_;
        sock_ = INVALID_SOCKET;
        return tmp;
    }
    void reset(SOCKET s = INVALID_SOCKET) {
        if (sock_ != INVALID_SOCKET) closesocket(sock_);
        sock_ = s;
    }
private:
    SOCKET sock_;
};
