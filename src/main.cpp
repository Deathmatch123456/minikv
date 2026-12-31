#include "minikv/config.hpp"
#include "minikv/logger.hpp"
#include "minikv/persistence.hpp"
#include "minikv/processor.hpp"
#include "minikv/storage.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    minikv::Config config;
    bool show_help = false;
    std::string error;
    if (!minikv::parse_options(argc, argv, config, show_help, error)) {
        std::cerr << "minikv: " << error << '\n';
        return 2;
    }
    if (show_help) {
        std::cout << "usage: minikv [--config FILE] [--aof PATH] [--fsync on|off] [--password-file FILE] "
                     "[--log-level LEVEL]\n";
        return 0;
    }
    minikv::set_log_level(config.log_level);
    std::string password;
    if (!config.password_file.empty() &&
        !minikv::read_password_file(config.password_file, password, error)) {
        std::cerr << "minikv: " << error << '\n';
        return 2;
    }

    try {
        minikv::Storage storage;
        minikv::Persistence persistence(config.aof_path, config.fsync);
        minikv::CommandProcessor processor(storage, persistence, password);
        bool authenticated = password.empty();
        std::string line;
        while (std::cout << "minikv> " && std::getline(std::cin, line)) {
            const auto result = processor.execute_line(line, authenticated);
            std::cout << result.output;
            if (result.close_connection) {
                break;
            }
        }
        minikv::log_info("command-line session ended");
    } catch (const std::exception& exception) {
        std::cerr << "(error) " << exception.what() << '\n';
        return 1;
    }
    return 0;
}
