#include "minikv/config.hpp"

#include <charconv>
#include <fstream>
#include <string_view>

namespace minikv {
namespace {

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

bool parse_size(const std::string& value, std::size_t& result) {
    unsigned long long parsed = 0;
    const auto* begin = value.data();
    const auto* end = begin + value.size();
    const auto conversion = std::from_chars(begin, end, parsed);
    if (conversion.ec != std::errc{} || conversion.ptr != end || parsed == 0 ||
        parsed > static_cast<unsigned long long>(static_cast<std::size_t>(-1))) {
        return false;
    }
    result = static_cast<std::size_t>(parsed);
    return true;
}

bool set_value(Config& config, const std::string& key, const std::string& value,
               std::string& error) {
    if (key == "host") {
        config.host = value;
    } else if (key == "aof") {
        config.aof_path = value;
    } else if (key == "fsync") {
        if (value != "on" && value != "off") {
            error = "fsync must be 'on' or 'off'";
            return false;
        }
        config.fsync = value == "on";
    } else if (key == "password_file") {
        config.password_file = value;
    } else if (key == "port") {
        unsigned int port = 0;
        const auto conversion = std::from_chars(value.data(), value.data() + value.size(), port);
        if (conversion.ec != std::errc{} || conversion.ptr != value.data() + value.size() ||
            port == 0 || port > 65535) {
            error = "invalid port value '" + value + "'";
            return false;
        }
        config.port = static_cast<std::uint16_t>(port);
    } else if (key == "max_request_bytes") {
        if (!parse_size(value, config.max_request_bytes)) {
            error = "invalid positive integer for max_request_bytes";
            return false;
        }
    } else if (key == "max_connections") {
        if (!parse_size(value, config.max_connections)) {
            error = "invalid positive integer for max_connections";
            return false;
        }
    } else if (key == "log_level") {
        if (value != "debug" && value != "info" && value != "warn" &&
            value != "error" && value != "off") {
            error = "invalid log_level '" + value + "'";
            return false;
        }
        config.log_level = value;
    } else {
        error = "unknown configuration key '" + key + "'";
        return false;
    }
    return true;
}

bool read_option_value(int& index, int argc, char** argv, const std::string& option,
                       std::string& value, std::string& error) {
    if (index + 1 >= argc) {
        error = "missing value for " + option;
        return false;
    }
    value = argv[++index];
    return true;
}

}  // namespace

bool load_config_file(const std::string& path, Config& config, std::string& error) {
    std::ifstream input(path);
    if (!input) {
        error = "cannot open config file '" + path + "'";
        return false;
    }
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        line = trim(std::move(line));
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            error = "invalid config entry at " + path + ":" + std::to_string(line_number);
            return false;
        }
        const auto key = trim(line.substr(0, separator));
        const auto value = trim(line.substr(separator + 1));
        if (!set_value(config, key, value, error)) {
            error += " at " + path + ":" + std::to_string(line_number);
            return false;
        }
    }
    if (input.bad()) {
        error = "failed to read config file '" + path + "'";
        return false;
    }
    return true;
}

bool parse_options(int argc, char** argv, Config& config, bool& show_help, std::string& error) {
    std::string config_path;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--config") {
            if (!read_option_value(i, argc, argv, argument, config_path, error)) {
                return false;
            }
        } else if (argument.rfind("--config=", 0) == 0) {
            config_path = argument.substr(9);
        }
    }
    if (!config_path.empty() && !load_config_file(config_path, config, error)) {
        return false;
    }

    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--help" || argument == "-h") {
            show_help = true;
            continue;
        }
        if (argument == "--config") {
            ++i;
            continue;
        }
        if (argument.rfind("--config=", 0) == 0) {
            continue;
        }

        std::string key;
        if (argument == "--host") {
            key = "host";
        } else if (argument == "--port") {
            key = "port";
        } else if (argument == "--aof") {
            key = "aof";
        } else if (argument == "--fsync") {
            key = "fsync";
        } else if (argument == "--password-file") {
            key = "password_file";
        } else if (argument == "--max-request-size") {
            key = "max_request_bytes";
        } else if (argument == "--max-connections") {
            key = "max_connections";
        } else if (argument == "--log-level") {
            key = "log_level";
        } else {
            error = "unknown option '" + argument + "'";
            return false;
        }
        std::string value;
        if (!read_option_value(i, argc, argv, argument, value, error) ||
            !set_value(config, key, value, error)) {
            return false;
        }
    }
    return true;
}

bool read_password_file(const std::string& path, std::string& password, std::string& error) {
    std::ifstream input(path, std::ios::binary);
    if (!input || !std::getline(input, password)) {
        error = "cannot read password file '" + path + "'";
        return false;
    }
    while (!password.empty() && (password.back() == '\r' || password.back() == '\n')) {
        password.pop_back();
    }
    if (password.empty()) {
        error = "password file must contain a non-empty first line";
        return false;
    }
    return true;
}

}  // namespace minikv
