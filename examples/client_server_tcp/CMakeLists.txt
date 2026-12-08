add_executable(server_tcp server.cpp)
target_link_libraries(server_tcp PRIVATE tcp_socket)

add_executable(client_tcp client.cpp)
target_link_libraries(client_tcp PRIVATE tcp_socket)
