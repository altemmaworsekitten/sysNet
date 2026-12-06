project(async_connections LANGUAGES CXX)
find_package(Threads REQUIRED)

add_executable(async_server server.cpp)
add_executable(async_client client.cpp)
target_link_libraries(async_server PRIVATE Threads::Threads)
target_link_libraries(async_client PRIVATE Threads::Threads)

if(WIN32)
    target_link_libraries(async_server PRIVATE ws2_32)
    target_link_libraries(async_client PRIVATE ws2_32)
endif()
