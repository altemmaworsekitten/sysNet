#include "game.hpp"

namespace {

bool show_result(char code) {
    switch (static_cast<rps::Result>(code)) {
    case rps::Result::win:
        std::cout << "You won!\n";
        return true;
    case rps::Result::loss:
        std::cout << "You lost.\n";
        return true;
    case rps::Result::draw:
        std::cout << "Draw.\n";
        return true;
    case rps::Result::invalid:
        std::cerr << "The server rejected the move.\n";
        return false;
    }
    std::cerr << "Unknown response from the server.\n";
    return false;
}

} // namespace

int main(int argc, char** argv) {
    Startup();
    const rps::NetworkCleanup cleanup;
    rps::ignore_broken_pipe();

    if (argc > 3) {
        std::cerr << "Usage: client [IPv4:port [1|2|3]]\n";
        return 1;
    }
    std::string address;
    if (argc >= 2) {
        address = argv[1];
    } else {
        std::cout << "Server IPv4:port [127.0.0.1:12345]: " << std::flush;
        if (!std::getline(std::cin, address)) {
            return 1;
        }
        if (address.empty()) {
            address = rps::default_address;
        }
    }
    const auto endpoint = rps::parse_address(address);
    if (!endpoint) {
        std::cerr << "Invalid IPv4 address or port.\n";
        return 1;
    }

    std::string input;
    if (argc == 3) {
        input = argv[2];
    } else {
        std::cout << "Choose 1 (rock), 2 (paper) or 3 (scissors): " << std::flush;
        if (!std::getline(std::cin, input)) {
            return 1;
        }
    }
    const auto choice = input.size() == 1 ? rps::parse_gesture(input.front()) : std::nullopt;
    if (!choice) {
        std::cerr << "Enter 1, 2 or 3.\n";
        return 1;
    }

    rps::Socket server(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    const auto* socket_address = reinterpret_cast<const sockaddr*>(&*endpoint);
    if (!server || connect(server.get(), socket_address, static_cast<int>(sizeof(*endpoint))) != 0) {
        std::cerr << "Cannot connect to " << address << '\n';
        return 1;
    }
    if (!rps::send_byte(server.get(), static_cast<char>(*choice))) {
        std::cerr << "Cannot send the move.\n";
        return 1;
    }
    std::cout << "Waiting for the other player..." << std::endl;
    const auto result = rps::read_byte(server.get());
    if (!result) {
        std::cerr << "Connection closed before the result arrived.\n";
        return 1;
    }
    return show_result(*result) ? 0 : 1;
}
