#include "minikv/config.hpp"
#include "minikv/logger.hpp"
#include "minikv/network.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    minikv::Config config;
    bool show_help = false;
    std::string error;
    if (!minikv::parse_options(argc, argv, config, show_help, error)) {
        std::cerr << "minikv-client: " << error << '\n';
        return 2;
    }
    if (show_help) {
        std::cout << "usage: minikv-client [--config FILE] [--host HOST] [--port PORT]\n";
        return 0;
    }
    minikv::set_log_level(config.log_level);

    minikv::TcpClient client;
    if (!client.connect_to(config.host, config.port, error)) {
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
