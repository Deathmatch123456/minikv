#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace minikv {

struct Config {
    std::string host = "127.0.0.1";
    std::uint16_t port = 6379;
    std::string aof_path = "minikv.aof";
    std::string password_file;
    bool fsync = false;
    std::size_t max_request_bytes = 64 * 1024;
    std::size_t max_connections = 128;
    std::string log_level = "info";
};

bool load_config_file(const std::string& path, Config& config, std::string& error);
bool parse_options(int argc, char** argv, Config& config, bool& show_help, std::string& error);
bool read_password_file(const std::string& path, std::string& password, std::string& error);

}  // namespace minikv
