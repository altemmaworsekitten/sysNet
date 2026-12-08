#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

class TcpSocket {
public:
    ~TcpSocket();
    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;

protected:
    TcpSocket();
    TcpSocket(TcpSocket&&) noexcept;
    void connect_to(const std::string& address, std::uint16_t port);
    void listen_on(const std::string& address, std::uint16_t port);
    TcpSocket accept_connection() const;
    void send(std::string_view message) const;
    std::optional<std::string> receive() const;

private:
    struct Impl;
    explicit TcpSocket(std::unique_ptr<Impl> socket);
    std::unique_ptr<Impl> socket_;
};

class TcpClient : private TcpSocket {
public:
    TcpClient(const std::string& address, std::uint16_t port);
    using TcpSocket::receive;
    using TcpSocket::send;

private:
    friend class TcpServer;
    explicit TcpClient(TcpSocket&& connection);
};

class TcpServer : private TcpSocket {
public:
    TcpServer(const std::string& address, std::uint16_t port);
    TcpClient accept() const;
};
