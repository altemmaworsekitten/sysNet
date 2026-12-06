#include <chat_console.hpp>

#include <atomic>

int main(int argc, char** argv) try {
    chat::Network network;
    chat::Console input;
    const auto config = chat::client_options(input, argc, argv);
    if (!config) {
        std::cerr << "Usage: async_client [IP:port [nickname]]\n";
        return 1;
    }
    auto socket = chat::connect_to(config->address);
    if (!socket || !chat::limit_send_time(socket.get()) || !chat::send_all(socket.get(), config->name + '\n')) {
        std::cerr << "Cannot connect to the chat.\n";
        return 1;
    }
    std::cout << "Connected. Type .exit to quit." << std::endl;

    std::atomic_bool receiving{true};
    std::jthread receiver([&](std::stop_token stop) {
        std::stop_callback on_stop(stop, [&] { socket.shutdown_both(); });
        chat::Lines lines(chat::max_display);
        char buffer[4096];
        for (;;) {
            const auto size = recv(socket.get(), buffer, static_cast<netsize_t>(sizeof(buffer)), 0);
            if (size < 0 && chat::interrupted(chat::socket_error())) {
                continue;
            }
            if (size <= 0 || !lines.push(std::string_view(buffer, static_cast<std::size_t>(size)), chat::show_message)) {
                break;
            }
        }
        receiving = false;
    });

    int exit_code = 0;
    bool quit = false;
    while (receiving && !quit && !input.finished()) {
        input.update();
        while (auto line = input.take()) {
            if (*line == ".exit") {
                quit = true;
                break;
            }
            if (chat::visible_text(*line) && !chat::send_all(socket.get(), *line + '\n')) {
                quit = true;
                exit_code = 1;
                break;
            }
        }
        if (!quit && !input.finished()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    }
    return exit_code;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
