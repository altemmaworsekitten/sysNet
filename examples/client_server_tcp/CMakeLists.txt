# Пример TCP: один клиент и сервер
add_executable(server_tcp server.cpp
        ../../include/tcp_socket.h
        ../../src/tcp_socket.cpp
)
add_executable(client_tcp client.cpp
        ../../include/tcp_socket.h
        ../../src/tcp_socket.cpp
)