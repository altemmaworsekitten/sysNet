#include "tcp_socket.h"

#include <iostream>

int main() {
    try {
        const TcpServer server("127.0.0.1", 12345);
        std::cout << "Listening on 127.0.0.1:12345" << std::endl;
        const auto client = server.accept();
        while (const auto message = client.receive()) {
            std::cout << "Client: " << *message << '\n';
            client.send(*message);
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
