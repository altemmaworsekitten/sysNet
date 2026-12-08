#include "serialized_data.hpp"
#include "tcp_socket.h"

#include <fstream>
#include <iostream>

int main(int argc, char* argv[]) {
    try {
        if (argc > 3) {
            throw std::invalid_argument("Usage: server_serialization [IPv4 address [log file]]");
        }
        const std::string address = argc >= 2 ? argv[1] : "127.0.0.1";
        const std::string log_path = argc == 3 ? argv[2] : "tickets.log";
        std::ofstream log(log_path, std::ios::app);
        log.exceptions(std::ios::failbit | std::ios::badbit);
        const TcpServer listener(address, 12345);
        std::cout << "Listening on " << address << ":12345" << std::endl;

        while (true) {
            const auto client = listener.accept();
            try {
                const auto data = client.receive();
                if (!data) {
                    continue;
                }
                try {
                    const auto ticket = ticket_wire::deserialize(*data);
                    log << ticket << '\n' << std::flush;
                    std::cout << ticket << std::endl;
                    client.send("OK");
                } catch (const std::invalid_argument& error) {
                    client.send(error.what());
                } catch (const std::ios_base::failure&) {
                    client.send("Could not save the ticket to the log");
                    throw;
                }
            } catch (const std::exception& error) {
                std::cerr << "Ticket error: " << error.what() << '\n';
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
