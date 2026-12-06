#pragma once

#include <chat.hpp>

#include <chrono>
#include <deque>
#include <thread>

#ifdef _WIN32
#include <conio.h>
#endif

namespace chat {

// A single input buffer is shared by the prompts and the chat loop. This also
// keeps piped input working when it contains the address, nickname and messages.
class Console {
public:
    void update() {
        if (ended_) {
            return;
        }
#ifdef _WIN32
        if (GetFileType(input_) == FILE_TYPE_CHAR) {
            read_console();
            return;
        }
        char bytes[4096];
        DWORD capacity = sizeof(bytes);
        if (GetFileType(input_) == FILE_TYPE_PIPE) {
            DWORD available = 0;
            if (!PeekNamedPipe(input_, nullptr, 0, nullptr, &available, nullptr)) {
                end();
                return;
            }
            if (available == 0) {
                return;
            }
            capacity = std::min(capacity, available);
        }
        DWORD size = 0;
        if (!ReadFile(input_, bytes, capacity, &size, nullptr) || size == 0) {
            end();
            return;
        }
#else
        pollfd_t input{STDIN_FILENO, POLLIN, 0};
        if (wait_sockets(&input, 1, 0) <= 0) {
            return;
        }
        char bytes[4096];
        const auto size = read(STDIN_FILENO, bytes, sizeof(bytes));
        if (size <= 0) {
            if (size == 0 || !interrupted(errno)) {
                end();
            }
            return;
        }
#endif
        if (!lines_.push(std::string_view(bytes, static_cast<std::size_t>(size)), [&](std::string_view line) {
                ready_.emplace_back(line);
                return true;
            })) {
            std::cerr << "Input line is too long.\n";
            ended_ = true;
        }
    }

    std::optional<std::string> take() {
        if (ready_.empty()) {
            return std::nullopt;
        }
        std::string line = std::move(ready_.front());
        ready_.pop_front();
        return line;
    }

    std::optional<std::string> prompt(std::string_view text) {
        std::cout << text << std::endl;
        while (!finished()) {
            update();
            if (auto line = take()) {
                return line;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        return std::nullopt;
    }

    bool finished() const { return ended_ && ready_.empty(); }

private:
    void end() {
        auto last = lines_.finish_input();
        if (!last.empty()) {
            ready_.push_back(std::move(last));
        }
        ended_ = true;
    }

#ifdef _WIN32
    static void echo(const wchar_t* text, DWORD size) {
        DWORD written = 0;
        WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), text, size, &written, nullptr);
    }

    void read_console() {
        while (_kbhit()) {
            const auto key = _getwch();
            if (key == 0 || key == 0xe0) {
                (void)_getwch();
            } else if (key == 26 || key == 4) {
                end();
                return;
            } else if (key == L'\r') {
                echo(L"\r\n", 2);
                const int size = static_cast<int>(editing_.size());
                const int required = WideCharToMultiByte(CP_UTF8, 0, editing_.data(), size, nullptr, 0, nullptr, nullptr);
                if (required > static_cast<int>(max_message)) {
                    std::cerr << "Input line is too long.\n";
                } else {
                    std::string line(static_cast<std::size_t>(required), '\0');
                    if (required > 0) {
                        WideCharToMultiByte(CP_UTF8, 0, editing_.data(), size, line.data(), required, nullptr, nullptr);
                    }
                    ready_.push_back(std::move(line));
                }
                editing_.clear();
            } else if (key == L'\b') {
                if (!editing_.empty()) {
                    editing_.pop_back();
                    echo(L"\b \b", 3);
                }
            } else if (key >= 32 && editing_.size() < max_message) {
                const auto character = static_cast<wchar_t>(key);
                editing_.push_back(character);
                echo(&character, 1);
            }
        }
    }

    HANDLE input_ = GetStdHandle(STD_INPUT_HANDLE);
    std::wstring editing_;
#endif
    Lines lines_{max_message};
    std::deque<std::string> ready_;
    bool ended_ = false;
};

struct ClientOptions {
    sockaddr_in address{};
    std::string name;
};

inline std::optional<ClientOptions> client_options(Console& console, int argc, char** argv) {
    if (argc > 3) {
        return std::nullopt;
    }
    const auto address = argc > 1 ? std::optional<std::string>(argv[1]) : console.prompt("Server IP:port:");
    if (!address) {
        return std::nullopt;
    }
    const auto parsed = endpoint(*address);
    if (!parsed) {
        return std::nullopt;
    }
    auto name = argc > 2 ? std::optional<std::string>(argv[2]) : console.prompt("Nickname:");
    if (!name || !valid_name(*name)) {
        return std::nullopt;
    }
    return ClientOptions{*parsed, std::move(*name)};
}

inline bool show_message(std::string_view line) {
    std::cout << line << std::endl;
    return true;
}

} // namespace chat
