#include "minikv/network.hpp"
#include "minikv/persistence.hpp"
#include "minikv/processor.hpp"
#include "minikv/storage.hpp"

#include <charconv>
#include <csignal>
#include <cstdint>
#include <fstream>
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
    std::string password_file;
    std::uint16_t port = 6379;
    int positional = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--password-file" && i + 1 < argc) {
            password_file = argv[++i];
        } else if (positional == 0) {
            host = argument;
            ++positional;
        } else if (positional == 1 && parse_port(argv[i], port)) {
            ++positional;
        } else {
            std::cerr << "usage: minikv-server [host] [port] [--password-file FILE]\n";
            return 2;
        }
    }

    std::string password;
    if (!password_file.empty()) {
        std::ifstream file(password_file, std::ios::binary);
        if (!file || !std::getline(file, password)) {
            std::cerr << "minikv-server: cannot read password file '" << password_file << "'\n";
            return 2;
        }
        while (!password.empty() && (password.back() == '\r' || password.back() == '\n')) {
            password.pop_back();
        }
        if (password.empty()) {
            std::cerr << "minikv-server: password file must contain a non-empty password\n";
            return 2;
        }
    }

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);
    try {
        minikv::Storage storage;
        minikv::Persistence persistence("minikv.aof");
        minikv::CommandProcessor processor(storage, persistence, password);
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
