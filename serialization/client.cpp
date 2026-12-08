#include "serialized_data.hpp"
#include "tcp_socket.h"

#include <algorithm>
#include <iostream>

namespace {
std::string prompt(std::string_view label) {
    std::cout << label;
    std::string line;
    if (!std::getline(std::cin, line)) {
        throw std::runtime_error("Input ended before the ticket was complete");
    }
    return line;
}
}

int main(int argc, char* argv[]) {
    try {
        if (argc > 2) {
            throw std::invalid_argument("Usage: client_serialization [server IPv4 address]");
        }
        Ticket ticket;
        ticket.name = prompt("Имя заявителя: ");
        ticket.description = prompt("Описание проблемы: ");
        ticket.priority = prompt("Приоритет: ");
        auto hours = prompt("Время решения (ч): ");
        std::replace(hours.begin(), hours.end(), ',', '.');
        std::size_t parsed = 0;
        ticket.hours = std::stod(hours, &parsed);
        if (hours.find_first_not_of(" \t", parsed) != std::string::npos) {
            throw std::invalid_argument("Expected a duration in hours");
        }

        const auto data = ticket_wire::serialize(ticket);
        const TcpClient connection(argc == 2 ? argv[1] : "127.0.0.1", 12345);
        connection.send(data);
        const auto response = connection.receive();
        if (!response || *response != "OK") {
            throw std::runtime_error(response.value_or("Server disconnected before confirming the ticket"));
        }
        std::cout << "Заявка принята.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
