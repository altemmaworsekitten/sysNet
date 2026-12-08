#include "tcp_socket.h"
#include <network_common.hpp>

#include <cerrno>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace {
constexpr std::uint32_t max_message_size = 64 * 1024;

class NetworkRuntime {
public:
    NetworkRuntime() {
#ifdef _WIN32
        WSADATA data{};
        const int error = WSAStartup(MAKEWORD(2, 2), &data);
        if (error != 0) {
            throw std::system_error(error, std::system_category(), "WSAStartup");
        }
#endif
    }

    ~NetworkRuntime() {
#ifdef _WIN32
        WSACleanup();
#endif
    }
};

int socket_error() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

bool interrupted(int error) {
#ifdef _WIN32
    return error == WSAEINTR;
#else
    return error == EINTR;
#endif
}

sockaddr_in ipv4_address(const std::string& address, std::uint16_t port) {
    sockaddr_in endpoint{};
    endpoint.sin_family = AF_INET;
    endpoint.sin_port = htons(port);
    if (inet_pton(AF_INET, address.c_str(), &endpoint.sin_addr) != 1) {
        throw std::invalid_argument("Invalid IPv4 address: " + address);
    }
    return endpoint;
}

void send_all(socket_t socket, std::string_view bytes) {
#ifdef MSG_NOSIGNAL
    constexpr int flags = MSG_NOSIGNAL;
#else
    constexpr int flags = 0;
#endif
    while (!bytes.empty()) {
        const auto count = ::send(socket, bytes.data(), static_cast<netsize_t>(bytes.size()), flags);
        if (count < 0) {
            const int error = socket_error();
            if (interrupted(error)) {
                continue;
            }
            throw std::system_error(error, std::system_category(), "send");
        }
        if (count == 0) {
            throw std::runtime_error("Connection closed during send");
        }
        bytes.remove_prefix(static_cast<std::size_t>(count));
    }
}

bool receive_exact(socket_t socket, char* bytes, std::size_t size) {
    std::size_t read = 0;
    while (read < size) {
        const auto count = ::recv(socket, bytes + read, static_cast<netsize_t>(size - read), 0);
        if (count < 0) {
            const int error = socket_error();
            if (interrupted(error)) {
                continue;
            }
            throw std::system_error(error, std::system_category(), "recv");
        }
        if (count == 0) {
            if (read == 0) {
                return false;
            }
            throw std::runtime_error("Incomplete TCP message");
        }
        read += static_cast<std::size_t>(count);
    }
    return true;
}
}

struct TcpSocket::Impl {
    NetworkRuntime runtime;
    socket_t descriptor;

    explicit Impl(const Impl* listener = nullptr)
        : descriptor(listener ? ::accept(listener->descriptor, nullptr, nullptr)
                              : ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) {
        if (descriptor == INVALID_SOCKET) {
            throw std::system_error(socket_error(), std::system_category(),
                                    listener ? "accept" : "socket");
        }
    }

    ~Impl() { ::close(descriptor); }
};

TcpSocket::TcpSocket() : TcpSocket(std::make_unique<Impl>()) {}
TcpSocket::TcpSocket(std::unique_ptr<Impl> socket) : socket_(std::move(socket)) {}
TcpSocket::TcpSocket(TcpSocket&&) noexcept = default;
TcpSocket::~TcpSocket() = default;

void TcpSocket::connect_to(const std::string& address, std::uint16_t port) {
    const auto endpoint = ipv4_address(address, port);
    if (::connect(socket_->descriptor, reinterpret_cast<const sockaddr*>(&endpoint), sizeof(endpoint)) != 0) {
        throw std::system_error(socket_error(), std::system_category(), "connect");
    }
}

void TcpSocket::listen_on(const std::string& address, std::uint16_t port) {
    const auto endpoint = ipv4_address(address, port);
#ifdef _WIN32
    constexpr int reuse_option = SO_EXCLUSIVEADDRUSE;
#else
    constexpr int reuse_option = SO_REUSEADDR;
#endif
    const int enabled = 1;
    if (::setsockopt(socket_->descriptor, SOL_SOCKET, reuse_option,
                     reinterpret_cast<const char*>(&enabled), sizeof(enabled)) != 0) {
        throw std::system_error(socket_error(), std::system_category(), "setsockopt");
    }
    if (::bind(socket_->descriptor, reinterpret_cast<const sockaddr*>(&endpoint), sizeof(endpoint)) != 0) {
        throw std::system_error(socket_error(), std::system_category(), "bind");
    }
    if (::listen(socket_->descriptor, SOMAXCONN) != 0) {
        throw std::system_error(socket_error(), std::system_category(), "listen");
    }
}

TcpSocket TcpSocket::accept_connection() const {
    return TcpSocket(std::make_unique<Impl>(socket_.get()));
}

void TcpSocket::send(std::string_view message) const {
    if (message.size() > max_message_size) {
        throw std::length_error("TCP message exceeds 64 KiB");
    }
    const std::uint32_t size = htonl(static_cast<std::uint32_t>(message.size()));
    send_all(socket_->descriptor, {reinterpret_cast<const char*>(&size), sizeof(size)});
    send_all(socket_->descriptor, message);
}

std::optional<std::string> TcpSocket::receive() const {
    std::uint32_t size = 0;
    if (!receive_exact(socket_->descriptor, reinterpret_cast<char*>(&size), sizeof(size))) {
        return std::nullopt;
    }
    size = ntohl(size);
    if (size > max_message_size) {
        throw std::length_error("TCP message exceeds 64 KiB");
    }
    std::string message(size, '\0');
    if (!receive_exact(socket_->descriptor, message.data(), message.size())) {
        throw std::runtime_error("TCP message body missing");
    }
    return message;
}

TcpClient::TcpClient(const std::string& address, std::uint16_t port) {
    connect_to(address, port);
}

TcpClient::TcpClient(TcpSocket&& connection) : TcpSocket(std::move(connection)) {}

TcpServer::TcpServer(const std::string& address, std::uint16_t port) {
    listen_on(address, port);
}

TcpClient TcpServer::accept() const {
    return TcpClient(accept_connection());
}
