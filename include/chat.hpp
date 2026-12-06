#pragma once

#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif

#include <iostream>
#include <network_common.hpp>
#include <polling.hpp>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/time.h>
#endif

namespace chat {

inline constexpr std::size_t max_name = 64;
inline constexpr std::size_t max_message = 4096;
inline constexpr std::size_t max_display = max_name + 2 + max_message;
inline constexpr std::size_t max_queue = 64 * 1024;
inline constexpr short poll_failed = POLLERR | POLLNVAL;
inline std::atomic_bool stopping{false};
static_assert(decltype(stopping)::is_always_lock_free);

inline void stop_server(int) { stopping.store(true, std::memory_order_relaxed); }

class Network {
public:
    Network() {
#ifdef _WIN32
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            throw std::runtime_error("WSAStartup failed");
        }
        output_code_page_ = GetConsoleOutputCP();
        if (output_code_page_ != 0 && output_code_page_ != CP_UTF8) {
            SetConsoleOutputCP(CP_UTF8);
        }
#else
        std::signal(SIGPIPE, SIG_IGN);
#endif
    }

    ~Network() {
#ifdef _WIN32
        if (output_code_page_ != 0 && output_code_page_ != CP_UTF8) {
            SetConsoleOutputCP(output_code_page_);
        }
#endif
        Cleanup();
    }
    Network(const Network&) = delete;
    Network& operator=(const Network&) = delete;

private:
#ifdef _WIN32
    UINT output_code_page_ = 0;
#endif
};

inline int socket_error() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

inline bool interrupted(int error) {
#ifdef _WIN32
    return error == WSAEINTR;
#else
    return error == EINTR;
#endif
}

inline bool would_block(int error) {
#ifdef _WIN32
    return error == WSAEWOULDBLOCK;
#else
    return error == EAGAIN || error == EWOULDBLOCK;
#endif
}

class Socket {
public:
    explicit Socket(socket_t fd = INVALID_SOCKET) : fd_(fd) {}
    ~Socket() { reset(); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept : fd_(std::exchange(other.fd_, INVALID_SOCKET)) {}
    Socket& operator=(Socket&& other) noexcept {
        if (this != &other) {
            reset();
            fd_ = std::exchange(other.fd_, INVALID_SOCKET);
        }
        return *this;
    }

    socket_t get() const { return fd_; }
    explicit operator bool() const { return fd_ != INVALID_SOCKET; }
    void reset() {
        if (*this) {
            close(std::exchange(fd_, INVALID_SOCKET));
        }
    }

    void shutdown_both() const {
#ifdef _WIN32
        shutdown(fd_, SD_BOTH);
#else
        shutdown(fd_, SHUT_RDWR);
#endif
    }

private:
    socket_t fd_;
};

inline bool nonblocking(socket_t fd, bool enabled = true) {
#ifdef _WIN32
    u_long mode = enabled ? 1UL : 0UL;
    return ioctlsocket(fd, FIONBIO, &mode) == 0;
#else
    const int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && fcntl(fd, F_SETFL, enabled ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK)) == 0;
#endif
}

inline bool limit_send_time(socket_t fd) {
#ifdef _WIN32
    const DWORD timeout = 2000;
#else
    const timeval timeout{2, 0};
#endif
    return setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout),
                      sizeof(timeout)) == 0;
}

inline int wait_sockets(pollfd_t* sockets, std::size_t size, int timeout) {
#ifdef _WIN32
    return poll(sockets, static_cast<ULONG>(size), timeout);
#else
    return poll(sockets, static_cast<nfds_t>(size), timeout);
#endif
}

inline std::optional<sockaddr_in> endpoint(std::string_view address) {
    const auto separator = address.find(':');
    if (separator == std::string_view::npos) {
        return std::nullopt;
    }
    const auto port_text = address.substr(separator + 1);
    unsigned int port = 0;
    const auto [end, error] = std::from_chars(port_text.data(), port_text.data() + port_text.size(), port);
    if (error != std::errc{} || end != port_text.data() + port_text.size() || port == 0 || port > 65535) {
        return std::nullopt;
    }
    sockaddr_in result{};
    result.sin_family = AF_INET;
    result.sin_port = htons(static_cast<unsigned short>(port));
    if (inet_pton(AF_INET, std::string(address.substr(0, separator)).c_str(), &result.sin_addr) != 1) {
        return std::nullopt;
    }
    return result;
}

inline Socket listen_at(const sockaddr_in& address) {
    Socket listener(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!listener) {
        return Socket{};
    }
    const int reuse = 1;
#ifndef _WIN32
    setsockopt(listener.get(), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#else
    setsockopt(listener.get(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#endif
    if (bind(listener.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 ||
        listen(listener.get(), SOMAXCONN) != 0 || !nonblocking(listener.get())) {
        return Socket{};
    }
    return listener;
}

inline Socket connect_to(const sockaddr_in& address) {
    Socket connection(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!connection || connect(connection.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        return Socket{};
    }
    return connection;
}

inline bool send_all(socket_t fd, std::string_view text) {
    while (!text.empty()) {
        const auto sent = send(fd, text.data(), static_cast<netsize_t>(text.size()), 0);
        if (sent > 0) {
            text.remove_prefix(static_cast<std::size_t>(sent));
        } else if (sent == 0 || !interrupted(socket_error())) {
            return false;
        }
    }
    return true;
}

inline bool write_pending(socket_t fd, std::string& pending) {
    if (pending.empty()) {
        return true;
    }
    const auto sent = send(fd, pending.data(), static_cast<netsize_t>(pending.size()), 0);
    if (sent > 0) {
        pending.erase(0, static_cast<std::size_t>(sent));
        return true;
    }
    if (sent == 0) {
        return false;
    }
    const int error = socket_error();
    return would_block(error) || interrupted(error);
}

class Lines {
public:
    explicit Lines(std::size_t limit) : limit_(limit) {}

    template <typename Handler>
    bool push(std::string_view bytes, Handler handle) {
        buffer_.append(bytes);
        std::size_t start = 0;
        for (auto end = buffer_.find('\n', start); end != std::string::npos; end = buffer_.find('\n', start)) {
            std::string_view line(buffer_.data() + start, end - start);
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            if (line.size() > limit_ || !handle(line)) {
                return false;
            }
            start = end + 1;
        }
        buffer_.erase(0, start);
        return buffer_.size() <= limit_ || (buffer_.size() == limit_ + 1 && buffer_.back() == '\r');
    }

    std::string finish_input() {
        if (!buffer_.empty() && buffer_.back() == '\r') {
            buffer_.pop_back();
        }
        return std::move(buffer_);
    }

private:
    std::size_t limit_;
    std::string buffer_;
};

inline bool visible_text(std::string_view text) {
    return std::ranges::all_of(text, [](unsigned char ch) { return ch >= 32 && ch != 127; });
}

inline bool valid_name(std::string_view name) {
    return !name.empty() && name.size() <= max_name && name.find_first_not_of(' ') != std::string_view::npos &&
           name.find(':') == std::string_view::npos && visible_text(name);
}

struct Conversation {
    Lines lines{max_message};
    std::string name;

    template <typename Joined, typename Message>
    bool receive(std::string_view bytes, Joined joined, Message message) {
        return lines.push(bytes, [&](std::string_view line) {
            if (name.empty()) {
                if (!valid_name(line)) {
                    return false;
                }
                name = line;
                joined(name);
            } else if (!line.empty()) {
                if (!visible_text(line)) {
                    return false;
                }
                std::string framed = name + ": ";
                framed.append(line);
                framed.push_back('\n');
                message(framed);
            }
            return true;
        });
    }
};

struct ServerOptions {
    std::string address = "127.0.0.1:12345";
    bool log_only = false;
};

inline std::optional<ServerOptions> server_options(int argc, char** argv) {
    ServerOptions options;
    bool address_set = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--log-only") {
            options.log_only = true;
        } else if (!address_set && endpoint(arg)) {
            options.address = arg;
            address_set = true;
        } else {
            return std::nullopt;
        }
    }
    return options;
}

} // namespace chat
