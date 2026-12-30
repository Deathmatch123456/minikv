#include "minikv/network.hpp"

#include <charconv>
#include <cstdint>
#include <iostream>
#include <string>

namespace {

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
    if (argc > 3) {
        std::cerr << "usage: minikv-client [host] [port]\n";
        return 2;
    }
    const std::string host = argc >= 2 ? argv[1] : "127.0.0.1";
    std::uint16_t port = 6379;
    if (argc == 3 && !parse_port(argv[2], port)) {
        std::cerr << "minikv-client: invalid port\n";
        return 2;
    }

    minikv::TcpClient client;
    std::string error;
    if (!client.connect_to(host, port, error)) {
        std::cerr << "minikv-client: " << error << '\n';
        return 1;
    }

    std::string line;
    while (std::getline(std::cin, line)) {
        std::string response;
        if (!client.exchange(line, response, error)) {
            std::cerr << "minikv-client: " << error << '\n';
            return 1;
        }
        std::cout << response;
        if (line == "EXIT" || line == "QUIT" || line == "exit" || line == "quit") {
            break;
        }
    }
    return 0;
}
