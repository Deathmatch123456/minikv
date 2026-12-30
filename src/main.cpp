#include "minikv/parser.hpp"
#include "minikv/persistence.hpp"
#include "minikv/storage.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <iostream>
#include <string>

namespace {

std::string uppercase(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return value;
}

bool parse_positive_seconds(const std::string& text, std::int64_t& seconds) {
    const auto* begin = text.data();
    const auto* end = begin + text.size();
    const auto result = std::from_chars(begin, end, seconds);
    return result.ec == std::errc{} && result.ptr == end && seconds > 0;
}

void print_usage(const std::string& command) {
    std::cout << "(error) wrong number of arguments for '" << command << "'\n";
}

}  // namespace

int main() {
    minikv::Storage storage;
    minikv::Persistence persistence("minikv.aof");
    try {
        for (const auto& command : persistence.replay()) {
            if (command.size() == 3 && command[0] == "SET") {
                storage.set(command[1], command[2]);
            } else if (command.size() == 4 && command[0] == "SET_AT") {
                std::int64_t milliseconds = 0;
                if (!parse_positive_seconds(command[3], milliseconds) && command[3] != "0") {
                    throw std::runtime_error("invalid expiry record in append-only log");
                }
                storage.set_expires_at(
                    command[1], command[2],
                    std::chrono::system_clock::time_point(std::chrono::milliseconds(milliseconds)));
            } else if (command.size() == 2 && command[0] == "DEL") {
                storage.del(command[1]);
            } else if (command.size() == 2 && command[0] == "PERSIST") {
                storage.persist(command[1]);
            } else {
                throw std::runtime_error("unsupported command in append-only log");
            }
        }
    } catch (const std::exception& exception) {
        std::cerr << "(error) " << exception.what() << '\n';
        return 1;
    }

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
        auto append_record = [&](const std::vector<std::string>& record) {
            std::string error;
            if (!persistence.append(record, error)) {
                std::cout << "(error) " << error << '\n';
                return false;
            }
            return true;
        };
        if (command == "EXIT" || command == "QUIT") {
            if (argc != 1) {
                print_usage(command);
                continue;
            }
            break;
        } else if (command == "SET") {
            if (argc == 3) {
                if (append_record({"SET", parsed.tokens[1], parsed.tokens[2]})) {
                    storage.set(parsed.tokens[1], parsed.tokens[2]);
                    std::cout << "OK\n";
                }
            } else if (argc == 5 && uppercase(parsed.tokens[3]) == "EX") {
                std::int64_t seconds = 0;
                if (!parse_positive_seconds(parsed.tokens[4], seconds)) {
                    std::cout << "(error) expiry must be a positive integer\n";
                } else {
                    const auto expires_at = std::chrono::system_clock::now() +
                                            std::chrono::seconds(seconds);
                    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
                        expires_at.time_since_epoch()).count();
                    if (append_record({"SET_AT", parsed.tokens[1], parsed.tokens[2],
                                       std::to_string(milliseconds)})) {
                        storage.set_expires_at(parsed.tokens[1], parsed.tokens[2], expires_at);
                        std::cout << "OK\n";
                    }
                }
            } else {
                print_usage(command);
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
                if (append_record({"DEL", parsed.tokens[1]})) {
                    std::cout << (storage.del(parsed.tokens[1]) ? 1 : 0) << '\n';
                }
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
        } else if (command == "TTL") {
            if (argc != 2) {
                print_usage(command);
            } else {
                std::cout << storage.ttl(parsed.tokens[1]) << '\n';
            }
        } else if (command == "PERSIST") {
            if (argc != 2) {
                print_usage(command);
            } else {
                if (append_record({"PERSIST", parsed.tokens[1]})) {
                    std::cout << (storage.persist(parsed.tokens[1]) ? 1 : 0) << '\n';
                }
            }
        } else if (command == "COMPACT") {
            if (argc != 1) {
                print_usage(command);
            } else {
                std::vector<std::vector<std::string>> snapshot;
                for (const auto& entry : storage.snapshot()) {
                    if (entry.expires_at) {
                        const auto milliseconds =
                            std::chrono::duration_cast<std::chrono::milliseconds>(
                                entry.expires_at->time_since_epoch()).count();
                        snapshot.push_back({"SET_AT", entry.key, entry.value,
                                            std::to_string(milliseconds)});
                    } else {
                        snapshot.push_back({"SET", entry.key, entry.value});
                    }
                }
                std::string error;
                if (persistence.compact(snapshot, error)) {
                    std::cout << "OK\n";
                } else {
                    std::cout << "(error) " << error << '\n';
                }
            }
        } else {
            std::cout << "(error) unknown command '" << parsed.tokens.front() << "'\n";
        }
    }
    return 0;
}
