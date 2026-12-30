#include "minikv/network.hpp"
#include "minikv/persistence.hpp"
#include "minikv/processor.hpp"
#include "minikv/storage.hpp"

#include <charconv>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <string>

namespace {

volatile std::sig_atomic_t stop_requested = 0;

void handle_signal(int) {
    stop_requested = 1;
}

bool parse_port(const char* text, std::uint16_t& port) {
    unsigned int value = 0;
    const auto* end = text + std::char_traits<char>::length(text);
    const auto result = std::from_chars(text, end, value);
    if (result.ec != std::errc{} || result.ptr != end || value == 0 || value > 65535) {
        return false;
    }
    port = static_cast<std::uint16_t>(value);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    std::string host = "127.0.0.1";
    std::uint16_t port = 6379;
    if (argc > 3 || (argc == 3 && !parse_port(argv[2], port))) {
        std::cerr << "usage: minikv-server [host] [port]\n";
        return 2;
    }
    if (argc >= 2) {
        host = argv[1];
    }

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);
    try {
        minikv::Storage storage;
        minikv::Persistence persistence("minikv.aof");
        minikv::CommandProcessor processor(storage, persistence);
        minikv::TcpServer server;
        if (server.run(host, port, processor, stop_requested) != 0) {
            std::cerr << "minikv-server: failed to start TCP listener on "
                      << host << ':' << port << '\n';
            return 1;
        }
    } catch (const std::exception& exception) {
        std::cerr << "minikv-server: " << exception.what() << '\n';
        return 1;
    }
    return 0;
}
