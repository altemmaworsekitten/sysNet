project(poll_connections LANGUAGES CXX)

add_executable(poll_server server.cpp)
add_executable(poll_client client.cpp)

if(WIN32)
    target_link_libraries(poll_server PRIVATE ws2_32)
    target_link_libraries(poll_client PRIVATE ws2_32)
endif()
