#include "minikv/parser.hpp"
#include "minikv/storage.hpp"

#include <algorithm>
#include <iostream>
#include <string>

namespace {

std::string uppercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return value;
}

void print_usage(const std::string& command) {
    std::cout << "(error) wrong number of arguments for '" << command << "'\n";
}

}  // namespace

int main() {
    minikv::Storage storage;
    std::string line;

    while (std::cout << "minikv> " && std::getline(std::cin, line)) {
        auto parsed = minikv::parse_command(line);
        if (!parsed) {
            std::cout << "(error) " << parsed.error << '\n';
            continue;
        }
        if (parsed.tokens.empty()) {
            continue;
        }

        const auto command = uppercase(parsed.tokens.front());
        const auto argc = parsed.tokens.size();
        if (command == "EXIT" || command == "QUIT") {
            if (argc != 1) {
                print_usage(command);
                continue;
            }
            break;
        } else if (command == "SET") {
            if (argc != 3) {
                print_usage(command);
            } else {
                storage.set(parsed.tokens[1], parsed.tokens[2]);
                std::cout << "OK\n";
            }
        } else if (command == "GET") {
            if (argc != 2) {
                print_usage(command);
            } else if (auto value = storage.get(parsed.tokens[1])) {
                std::cout << *value << '\n';
            } else {
                std::cout << "(nil)\n";
            }
        } else if (command == "DEL") {
            if (argc != 2) {
                print_usage(command);
            } else {
                std::cout << (storage.del(parsed.tokens[1]) ? 1 : 0) << '\n';
            }
        } else if (command == "EXISTS") {
            if (argc != 2) {
                print_usage(command);
            } else {
                std::cout << (storage.exists(parsed.tokens[1]) ? 1 : 0) << '\n';
            }
        } else if (command == "KEYS") {
            if (argc != 1) {
                print_usage(command);
            } else {
                for (const auto& key : storage.keys()) {
                    std::cout << key << '\n';
                }
            }
        } else {
            std::cout << "(error) unknown command '" << parsed.tokens.front() << "'\n";
        }
    }
    return 0;
}
