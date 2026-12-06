#include <chat.hpp>

#include <vector>

namespace {

struct Peer {
    explicit Peer(chat::Socket socket) : connection(std::move(socket)) {}

    chat::Socket connection;
    chat::Conversation conversation;
    std::string output;
};

void queue_message(std::vector<Peer>& peers, const Peer& sender, std::string_view text) {
    for (auto& peer : peers) {
        if (&peer == &sender || !peer.connection || peer.conversation.name.empty()) {
            continue;
        }
        if (peer.output.size() + text.size() > chat::max_queue) {
            peer.connection.reset();
        } else {
            peer.output.append(text);
        }
    }
}

void read_peer(std::vector<Peer>& peers, Peer& peer, bool log_only) {
    char buffer[4096];
    const auto size = recv(peer.connection.get(), buffer, static_cast<netsize_t>(sizeof(buffer)), 0);
    if (size < 0) {
        const int error = chat::socket_error();
        if (chat::would_block(error) || chat::interrupted(error)) {
            return;
        }
    }
    if (size <= 0 || !peer.conversation.receive(
            std::string_view(buffer, static_cast<std::size_t>(size)),
            [](const std::string& name) { std::cout << "Connected: " << name << std::endl; },
            [&](std::string_view message) {
                std::cout << message << std::flush;
                if (!log_only) {
                    queue_message(peers, peer, message);
                }
            })) {
        peer.connection.reset();
    }
}

} // namespace

int main(int argc, char** argv) try {
    chat::Network network;
    const auto options = chat::server_options(argc, argv);
    if (!options) {
        std::cerr << "Usage: poll_server [IP:port] [--log-only]\n";
        return 1;
    }
    auto listener = chat::listen_at(*chat::endpoint(options->address));
    if (!listener) {
        std::cerr << "Cannot listen on " << options->address << '\n';
        return 1;
    }
    std::signal(SIGINT, chat::stop_server);
    std::signal(SIGTERM, chat::stop_server);
    std::cout << "Listening on " << options->address << std::endl;

    std::vector<Peer> peers;
    std::vector<pollfd_t> descriptors;
    while (!chat::stopping) {
        descriptors.clear();
        descriptors.push_back({listener.get(), POLLIN, 0});
        for (const auto& peer : peers) {
            const auto events = static_cast<short>(POLLIN | (peer.output.empty() ? 0 : POLLOUT));
            descriptors.push_back({peer.connection.get(), events, 0});
        }
        const int count = chat::wait_sockets(descriptors.data(), descriptors.size(), 200);
        if (count < 0 && chat::interrupted(chat::socket_error())) {
            continue;
        }
        if (count < 0 || (descriptors.front().revents & (chat::poll_failed | POLLHUP))) {
            std::cerr << "Listener poll failed.\n";
            return 1;
        }
        for (std::size_t i = 0; i < peers.size(); ++i) {
            auto& peer = peers[i];
            const auto events = descriptors[i + 1].revents;
            if (peer.connection && (events & (POLLIN | POLLHUP))) {
                read_peer(peers, peer, options->log_only);
            }
            if (peer.connection && (events & chat::poll_failed)) {
                peer.connection.reset();
            }
            if (peer.connection && (events & POLLOUT) && !chat::write_pending(peer.connection.get(), peer.output)) {
                peer.connection.reset();
            }
        }
        std::erase_if(peers, [](const Peer& peer) { return !peer.connection; });
        if (descriptors.front().revents & POLLIN) {
            chat::Socket fd(accept(listener.get(), nullptr, nullptr));
            if (fd && chat::nonblocking(fd.get())) {
                peers.emplace_back(std::move(fd));
            }
        }
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
