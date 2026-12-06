#include <chat_console.hpp>

int main(int argc, char** argv) try {
    chat::Network network;
    chat::Console input;
    const auto config = chat::client_options(input, argc, argv);
    if (!config) {
        std::cerr << "Usage: poll_client [IP:port [nickname]]\n";
        return 1;
    }
    auto socket = chat::connect_to(config->address);
    if (!socket || !chat::nonblocking(socket.get())) {
        std::cerr << "Cannot connect to the chat.\n";
        return 1;
    }
    std::cout << "Connected. Type .exit to quit." << std::endl;

    chat::Lines lines(chat::max_display);
    std::string output = config->name + '\n';
    bool quit = false;
    while (!quit || !output.empty()) {
        if (!quit) {
            input.update();
            while (auto line = input.take()) {
                if (*line == ".exit") {
                    quit = true;
                    break;
                }
                if (chat::visible_text(*line)) {
                    if (output.size() + line->size() + 1 > chat::max_queue) {
                        std::cerr << "Server is not reading messages.\n";
                        return 1;
                    }
                    output += *line + '\n';
                }
            }
            quit = quit || input.finished();
        }
        if (quit && output.empty()) {
            break;
        }

        const auto events = static_cast<short>(POLLIN | (output.empty() ? 0 : POLLOUT));
        pollfd_t ready{socket.get(), events, 0};
        const int count = chat::wait_sockets(&ready, 1, quit ? 2000 : 25);
        if (count < 0 && chat::interrupted(chat::socket_error())) {
            continue;
        }
        if (count < 0 || (ready.revents & chat::poll_failed) || (quit && count == 0)) {
            return 1;
        }
        if (ready.revents & (POLLIN | POLLHUP)) {
            char buffer[4096];
            const auto size = recv(socket.get(), buffer, static_cast<netsize_t>(sizeof(buffer)), 0);
            if (size == 0) {
                return 0;
            }
            if (size > 0) {
                if (!lines.push(std::string_view(buffer, static_cast<std::size_t>(size)), chat::show_message)) {
                    return 1;
                }
            } else {
                const int error = chat::socket_error();
                if (!chat::would_block(error) && !chat::interrupted(error)) {
                    return 1;
                }
            }
        }
        if ((ready.revents & POLLOUT) && !chat::write_pending(socket.get(), output)) {
            return 1;
        }
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
