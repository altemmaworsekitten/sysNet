#include "game.hpp"

#include <array>

namespace {

bool accept_player(socket_t listener, rps::Socket& player, std::size_t number) {
    socket_t fd;
    do {
        fd = accept(listener, nullptr, nullptr);
    } while (fd == INVALID_SOCKET && rps::interrupted());
    if (fd == INVALID_SOCKET) {
        return false;
    }
    player.reset(fd);
    std::cout << "Player " << number << " connected." << std::endl;
    return true;
}

} // namespace

int main(int argc, char** argv) {
    Startup();
    const rps::NetworkCleanup cleanup;
    rps::ignore_broken_pipe();

    const std::string_view address = argc == 2 ? std::string_view(argv[1]) : rps::default_address;
    const auto endpoint = rps::parse_address(address);
    if (argc > 2 || !endpoint) {
        std::cerr << "Usage: server [IPv4:port]\n";
        return 1;
    }

    rps::Socket listener(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!listener) {
        std::cerr << "Cannot create a TCP socket.\n";
        return 1;
    }
#ifndef _WIN32
    const int reuse = 1;
    setsockopt(listener.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
    const auto* socket_address = reinterpret_cast<const sockaddr*>(&*endpoint);
    if (bind(listener.get(), socket_address, static_cast<int>(sizeof(*endpoint))) != 0 || listen(listener.get(), 2) != 0) {
        std::cerr << "Cannot listen on " << address << '\n';
        return 1;
    }
    std::cout << "Listening on " << address << std::endl;

    std::array<rps::Socket, 2> players{rps::Socket(INVALID_SOCKET), rps::Socket(INVALID_SOCKET)};
    for (std::size_t i = 0; i < players.size(); ++i) {
        if (!accept_player(listener.get(), players[i], i + 1)) {
            std::cerr << "Cannot accept a player.\n";
            return 1;
        }
    }

    std::array<rps::Gesture, 2> choices{};
    for (std::size_t i = 0; i < players.size(); ++i) {
        auto& player = players[i];
        for (;;) {
            const auto code = rps::read_byte(player.get());
            if (code) {
                if (const auto gesture = rps::parse_gesture(*code)) {
                    choices[i] = *gesture;
                    break;
                }
                rps::send_byte(player.get(), static_cast<char>(rps::Result::invalid));
            }
            player.reset();
            std::cout << "Waiting for a replacement for player " << i + 1 << '.' << std::endl;
            if (!accept_player(listener.get(), player, i + 1)) {
                std::cerr << "Cannot accept a replacement player.\n";
                return 1;
            }
        }
    }

    const auto [first, second] = rps::play(choices[0], choices[1]);
    const bool first_sent = rps::send_byte(players[0].get(), static_cast<char>(first));
    const bool second_sent = rps::send_byte(players[1].get(), static_cast<char>(second));
    if (!first_sent || !second_sent) {
        std::cerr << "A player disconnected before receiving the result.\n";
        return 1;
    }
}
