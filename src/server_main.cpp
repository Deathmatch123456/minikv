#include "minikv/config.hpp"
#include "minikv/logger.hpp"
#include "minikv/network.hpp"
#include "minikv/persistence.hpp"
#include "minikv/processor.hpp"
#include "minikv/storage.hpp"

#include <csignal>
#include <iostream>
#include <string>

namespace {

volatile std::sig_atomic_t stop_requested = 0;

void handle_signal(int) {
    stop_requested = 1;
}

}  // namespace

int main(int argc, char** argv) {
    minikv::Config config;
    bool show_help = false;
    std::string error;
    if (!minikv::parse_options(argc, argv, config, show_help, error)) {
        std::cerr << "minikv-server: " << error << '\n';
        return 2;
    }
    if (show_help) {
        std::cout << "usage: minikv-server [--config FILE] [--host HOST] [--port PORT] "
                     "[--aof PATH] [--fsync on|off] [--password-file FILE] [--max-request-size BYTES] "
                     "[--max-connections COUNT] [--log-level LEVEL]\n";
        return 0;
    }
    minikv::set_log_level(config.log_level);
    std::string password;
    if (!config.password_file.empty() &&
        !minikv::read_password_file(config.password_file, password, error)) {
        std::cerr << "minikv-server: " << error << '\n';
        return 2;
    }

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);
    try {
        minikv::Storage storage;
        minikv::Persistence persistence(config.aof_path, config.fsync);
        minikv::CommandProcessor processor(storage, persistence, password);
        minikv::TcpServer server;
        minikv::log_info("starting listener on " + config.host + ":" +
                         std::to_string(config.port));
        if (server.run(config.host, config.port, processor, stop_requested,
                       config.max_request_bytes, config.max_connections) != 0) {
            minikv::log_error("failed to start TCP listener");
            return 1;
        }
        minikv::log_info("server stopped");
    } catch (const std::exception& exception) {
        minikv::log_error(exception.what());
        return 1;
    }
    return 0;
}
