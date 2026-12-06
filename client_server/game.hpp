#pragma once

#include <iostream>
#include <network_common.hpp>

#include <cerrno>
#include <charconv>
#include <csignal>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace rps {

inline constexpr std::string_view default_address = "127.0.0.1:12345";

enum class Gesture : char { rock = '1', paper = '2', scissors = '3' };
enum class Result : char { win = 'W', loss = 'L', draw = 'D', invalid = 'I' };

inline std::optional<Gesture> parse_gesture(char value) {
    switch (value) {
    case '1': return Gesture::rock;
    case '2': return Gesture::paper;
    case '3': return Gesture::scissors;
    default: return std::nullopt;
    }
}

inline std::pair<Result, Result> play(Gesture first, Gesture second) {
    const int difference = static_cast<int>(first) - static_cast<int>(second);
    if (difference == 0) {
        return {Result::draw, Result::draw};
    }
    if ((difference + 3) % 3 == 1) {
        return {Result::win, Result::loss};
    }
    return {Result::loss, Result::win};
}

class Socket {
public:
    explicit Socket(socket_t fd) : fd_(fd) {}
    ~Socket() { reset(); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    socket_t get() const { return fd_; }
    explicit operator bool() const { return fd_ != INVALID_SOCKET; }
    void reset(socket_t replacement = INVALID_SOCKET) {
        if (*this) {
            close(fd_);
        }
        fd_ = replacement;
    }

private:
    socket_t fd_;
};

struct NetworkCleanup {
    ~NetworkCleanup() { Cleanup(); }
};

inline void ignore_broken_pipe() {
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif
}

inline bool interrupted() {
#ifdef _WIN32
    return WSAGetLastError() == WSAEINTR;
#else
    return errno == EINTR;
#endif
}

inline bool send_byte(socket_t fd, char value) {
    for (;;) {
        const auto count = send(fd, &value, 1, 0);
        if (count >= 0 || !interrupted()) {
            return count == 1;
        }
    }
}

inline std::optional<char> read_byte(socket_t fd) {
    char value = '\0';
    for (;;) {
        const auto count = recv(fd, &value, 1, 0);
        if (count == 1) {
            return value;
        }
        if (count == 0 || !interrupted()) {
            return std::nullopt;
        }
    }
}

inline std::optional<sockaddr_in> parse_address(std::string_view address) {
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
    sockaddr_in endpoint{};
    endpoint.sin_family = AF_INET;
    endpoint.sin_port = htons(static_cast<unsigned short>(port));
    const std::string ip(address.substr(0, separator));
    if (inet_pton(AF_INET, ip.c_str(), &endpoint.sin_addr) != 1) {
        return std::nullopt;
    }
    return endpoint;
}

} // namespace rps
