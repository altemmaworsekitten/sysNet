#include "tcp_socket.h"

#include <iostream>
#include <stdexcept>

int main() {
    try {
        std::cout << "IPv4 address and port [127.0.0.1:12345]: ";
        std::string endpoint;
        if (!std::getline(std::cin, endpoint)) {
            return 0;
        }
        if (endpoint.empty()) {
            endpoint = "127.0.0.1:12345";
        }
        const auto separator = endpoint.find(':');
        if (separator == std::string::npos) {
            throw std::invalid_argument("Expected IPv4:port");
        }
        const auto port_text = endpoint.substr(separator + 1);
        std::size_t parsed = 0;
        const int port = std::stoi(port_text, &parsed);
        if (parsed != port_text.size() || port < 1 || port > 65535) {
            throw std::invalid_argument("Port must be between 1 and 65535");
        }
        TcpClient client(endpoint.substr(0, separator), static_cast<std::uint16_t>(port));
        std::cout << "Connected. Enter a line, or .exit to quit.\n";
        for (std::string line; std::getline(std::cin, line) && line != ".exit";) {
            client.send(line);
            const auto response = client.receive();
            if (!response) {
                throw std::runtime_error("Server disconnected before replying");
            }
            std::cout << "Server: " << *response << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
