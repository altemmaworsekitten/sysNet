#pragma once
#include <network_common.hpp>

class TcpSocket {
public:
    TcpSocket();
    ~TcpSocket();

    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;


private:
    socket_t socket_ = INVALID_SOCKET;
};