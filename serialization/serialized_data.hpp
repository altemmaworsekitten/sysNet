#pragma once

#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>

struct Ticket {
    std::string name;
    std::string description;
    std::string priority;
    double hours{};
};

namespace ticket_wire {
static_assert(sizeof(double) == sizeof(std::uint64_t) && std::numeric_limits<double>::is_iec559);
constexpr std::size_t max_field_size = 4096;

inline void validate(const Ticket& ticket) {
    for (const auto* field : {&ticket.name, &ticket.description, &ticket.priority}) {
        if (field->empty() || field->size() > max_field_size ||
            field->find_first_of("\r\n") != std::string::npos ||
            field->find('\0') != std::string::npos) {
            throw std::invalid_argument("Each text field must contain 1–4096 bytes on a single line");
        }
    }
    if (!std::isfinite(ticket.hours) || ticket.hours < 0) {
        throw std::invalid_argument("Resolution time must be a non-negative finite number");
    }
}

template <typename UInt>
void append_integer(std::string& data, UInt value) {
    for (std::size_t byte = sizeof(UInt); byte > 0; --byte) {
        const auto octet = static_cast<unsigned char>(value >> ((byte - 1) * 8));
        data.push_back(std::bit_cast<char>(octet));
    }
}

template <typename UInt>
UInt read_integer(std::string_view& data) {
    if (data.size() < sizeof(UInt)) {
        throw std::invalid_argument("Incomplete numeric field");
    }
    UInt value = 0;
    for (unsigned char byte : data.substr(0, sizeof(UInt))) {
        value = static_cast<UInt>((value << 8) | byte);
    }
    data.remove_prefix(sizeof(UInt));
    return value;
}

inline std::string serialize(const Ticket& ticket) {
    validate(ticket);
    std::string data;
    for (const auto* field : {&ticket.name, &ticket.description, &ticket.priority}) {
        append_integer(data, static_cast<std::uint32_t>(field->size()));
        data += *field;
    }
    append_integer(data, std::bit_cast<std::uint64_t>(ticket.hours));
    return data;
}

inline std::string read_text(std::string_view& data) {
    const auto length = read_integer<std::uint32_t>(data);
    if (length > max_field_size || length > data.size()) {
        throw std::invalid_argument("Invalid text field length");
    }
    std::string field(data.substr(0, length));
    data.remove_prefix(length);
    return field;
}

inline Ticket deserialize(std::string_view data) {
    Ticket ticket{
        read_text(data),
        read_text(data),
        read_text(data),
        std::bit_cast<double>(read_integer<std::uint64_t>(data)),
    };
    if (!data.empty()) {
        throw std::invalid_argument("Unexpected bytes after the ticket");
    }
    validate(ticket);
    return ticket;
}
}

inline std::ostream& operator<<(std::ostream& out, const Ticket& ticket) {
    return out << "Заявитель: " << ticket.name
               << "\nОписание: " << ticket.description
               << "\nПриоритет: " << ticket.priority
               << "\nВремя решения (ч): " << ticket.hours << '\n';
}
