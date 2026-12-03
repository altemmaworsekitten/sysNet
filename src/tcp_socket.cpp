#include "tcp_socket.h"

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>

TcpSocket::TcpSocket() {
    socket_ = ::socket(AF_INET, SOCK_STREAM, 0);

    if (socket_ == INVALID_SOCKET) {
        throw std::runtime_error(
            std::string("Не удалось создать сокет: ") + std::strerror(errno));
    }
}

TcpSocket::~TcpSocket() {
    if (socket_ != INVALID_SOCKET) {
        ::close(socket_);
    }
}
