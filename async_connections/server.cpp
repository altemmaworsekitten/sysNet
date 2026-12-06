#include <chat.hpp>

#include <atomic>
#include <list>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace {

struct Peer {
    explicit Peer(chat::Socket socket) : connection(std::move(socket)) {}

    void send_message(std::string_view message) {
        std::lock_guard lock(send_mutex);
        if (!chat::send_all(connection.get(), message)) {
            connection.shutdown_both();
        }
    }

    chat::Socket connection;
    std::mutex send_mutex;
    std::atomic_bool finished{false};
};

class Room {
public:
    explicit Room(bool log_only) : log_only_(log_only) {}

    void handle(const std::shared_ptr<Peer>& peer) {
        chat::Conversation conversation;
        char buffer[4096];
        for (;;) {
            const auto size = recv(peer->connection.get(), buffer, static_cast<netsize_t>(sizeof(buffer)), 0);
            if (size < 0 && chat::interrupted(chat::socket_error())) {
                continue;
            }
            if (size <= 0 || !conversation.receive(
                    std::string_view(buffer, static_cast<std::size_t>(size)),
                    [&](const std::string& name) { join(peer, name); },
                    [&](std::string_view message) { publish(peer, message); })) {
                break;
            }
        }
        {
            std::lock_guard lock(mutex_);
            std::erase(peers_, peer);
        }
        peer->connection.shutdown_both();
        peer->finished = true;
    }

private:
    void join(const std::shared_ptr<Peer>& peer, const std::string& name) {
        std::lock_guard lock(mutex_);
        peers_.push_back(peer);
        std::cout << "Connected: " << name << std::endl;
    }

    void publish(const std::shared_ptr<Peer>& sender, std::string_view message) {
        std::vector<std::shared_ptr<Peer>> recipients;
        {
            std::lock_guard lock(mutex_);
            std::cout << message << std::flush;
            if (!log_only_) {
                recipients = peers_;
            }
        }
        // Socket writes are serialized per receiver. Keeping a shared reference
        // to the peer prevents descriptor reuse during a concurrent broadcast.
        for (const auto& peer : recipients) {
            if (peer != sender) {
                peer->send_message(message);
            }
        }
    }

    bool log_only_;
    std::mutex mutex_;
    std::vector<std::shared_ptr<Peer>> peers_;
};

struct Worker {
    Worker(std::shared_ptr<Peer> peer, Room& room)
        : peer(std::move(peer)), thread([connection = this->peer, &room] { room.handle(connection); }) {}

    std::shared_ptr<Peer> peer;
    std::jthread thread;
};

} // namespace

int main(int argc, char** argv) try {
    chat::Network network;
    const auto options = chat::server_options(argc, argv);
    if (!options) {
        std::cerr << "Usage: async_server [IP:port] [--log-only]\n";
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

    Room room(options->log_only);
    std::list<Worker> workers;
    int exit_code = 0;
    try {
        while (!chat::stopping) {
            workers.remove_if([](const Worker& worker) { return worker.peer->finished.load(); });
            pollfd_t ready{listener.get(), POLLIN, 0};
            const int count = chat::wait_sockets(&ready, 1, 200);
            if (count < 0 && chat::interrupted(chat::socket_error())) {
                continue;
            }
            if (count < 0 || (ready.revents & chat::poll_failed)) {
                std::cerr << "Listener poll failed.\n";
                exit_code = 1;
                break;
            }
            if (ready.revents & POLLIN) {
                chat::Socket fd(accept(listener.get(), nullptr, nullptr));
                if (fd && chat::nonblocking(fd.get(), false) && chat::limit_send_time(fd.get())) {
                    workers.emplace_back(std::make_shared<Peer>(std::move(fd)), room);
                }
            }
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        exit_code = 1;
    }
    for (const auto& worker : workers) {
        worker.peer->connection.shutdown_both();
    }
    return exit_code;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
