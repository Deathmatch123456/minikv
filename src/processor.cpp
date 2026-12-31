#include "minikv/processor.hpp"

#include "minikv/parser.hpp"
#include "minikv/logger.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace minikv {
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

bool parse_integer(const std::string& text, std::int64_t& value) {
    const auto* begin = text.data();
    const auto* end = begin + text.size();
    const auto result = std::from_chars(begin, end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

bool parse_expiration_time(const std::string& text,
                           std::chrono::system_clock::time_point& expires_at) {
    std::int64_t milliseconds = 0;
    if (!parse_integer(text, milliseconds)) {
        return false;
    }
    const auto minimum = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::time_point::min().time_since_epoch()).count();
    const auto maximum = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::time_point::max().time_since_epoch()).count();
    if (milliseconds < minimum || milliseconds > maximum) {
        return false;
    }
    expires_at = std::chrono::system_clock::time_point(
        std::chrono::duration_cast<std::chrono::system_clock::duration>(
            std::chrono::milliseconds(milliseconds)));
    return true;
}

bool expiration_after_seconds(std::int64_t seconds,
                              std::chrono::system_clock::time_point& expires_at) {
    const auto now = std::chrono::system_clock::now();
    const auto maximum = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::time_point::max() - now).count();
    if (seconds > maximum) {
        return false;
    }
    expires_at = now + std::chrono::seconds(seconds);
    return true;
}

bool secure_equal(const std::string& left, const std::string& right) {
    const auto length = std::max(left.size(), right.size());
    std::size_t difference = left.size() ^ right.size();
    for (std::size_t i = 0; i < length; ++i) {
        const auto left_byte = i < left.size() ? static_cast<unsigned char>(left[i]) : 0;
        const auto right_byte = i < right.size() ? static_cast<unsigned char>(right[i]) : 0;
        difference |= left_byte ^ right_byte;
    }
    return difference == 0;
}

void replay_record(Storage& storage, const std::vector<std::string>& record) {
    std::chrono::system_clock::time_point expires_at;
    if (record.size() == 3 && record[0] == "SET") {
        storage.set(record[1], record[2]);
    } else if (record.size() == 4 && record[0] == "SET_AT" &&
               parse_expiration_time(record[3], expires_at)) {
        storage.set_expires_at(record[1], record[2], expires_at);
    } else if (record.size() == 2 && record[0] == "DEL") {
        storage.del(record[1]);
    } else if (record.size() == 2 && record[0] == "PERSIST") {
        storage.persist(record[1]);
    } else if (record.size() == 3 && record[0] == "EXPIREAT" &&
               parse_expiration_time(record[2], expires_at)) {
        storage.set_expiration_at(record[1], expires_at);
    } else if (record.size() == 2 && record[0] == "INCR") {
        storage.increment(record[1], 1);
    } else if (record.size() == 2 && record[0] == "DECR") {
        storage.increment(record[1], -1);
    } else if (record.size() >= 3 && record[0] == "LPUSH") {
        storage.push_left(record[1], {record.begin() + 2, record.end()});
    } else if (record.size() >= 3 && record[0] == "RPUSH") {
        storage.push_right(record[1], {record.begin() + 2, record.end()});
    } else if (record.size() == 2 && record[0] == "LPOP") {
        storage.pop_left(record[1]);
    } else if (record.size() == 4 && record[0] == "HSET") {
        storage.hash_set(record[1], record[2], record[3]);
    } else if (record.size() == 3 && record[0] == "HDEL") {
        storage.hash_delete(record[1], record[2]);
    } else {
        throw std::runtime_error("unsupported command in append-only log");
    }
}

std::vector<std::string> tail(const std::vector<std::string>& tokens, std::size_t start) {
    return {tokens.begin() + static_cast<std::ptrdiff_t>(start), tokens.end()};
}

void print_usage(std::ostringstream& output, const std::string& command) {
    output << "(error) wrong number of arguments for '" << command << "'\n";
}

bool wrong_type(const Storage& storage, const std::string& key, Storage::ValueType expected) {
    const auto type = storage.type_of(key);
    return type && *type != expected;
}

}  // namespace

CommandProcessor::CommandProcessor(Storage& storage, Persistence& persistence, std::string password)
    : storage_(storage), persistence_(persistence), password_(std::move(password)) {
    for (const auto& command : persistence_.replay()) {
        replay_record(storage_, command);
    }
}

CommandResult CommandProcessor::execute_line(const std::string& line, bool& authenticated) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream output;
    const auto parsed = parse_command(line);
    if (!parsed) {
        output << "(error) " << parsed.error << '\n';
        return {output.str(), false};
    }
    if (parsed.tokens.empty()) {
        return {};
    }

    const auto& tokens = parsed.tokens;
    const auto command = uppercase(tokens.front());
    const auto argc = tokens.size();
    commands_processed_.fetch_add(1, std::memory_order_relaxed);
    log_debug("command=" + command);
    auto append_record = [&](const std::vector<std::string>& record) {
        std::string error;
        if (!persistence_.append(record, error)) {
            output << "(error) " << error << '\n';
            return false;
        }
        return true;
    };

    if (command == "AUTH") {
        if (argc != 2) {
            print_usage(output, command);
        } else if (password_.empty()) {
            output << "(error) AUTH is not enabled\n";
        } else if (!secure_equal(tokens[1], password_)) {
            authenticated = false;
            output << "(error) invalid password\n";
        } else {
            authenticated = true;
            output << "OK\n";
        }
        return {output.str(), false};
    }
    if (!password_.empty() && !authenticated) {
        output << "(error) NOAUTH authentication required\n";
        return {output.str(), false};
    }

    if (command == "EXIT" || command == "QUIT") {
        if (argc != 1) {
            print_usage(output, command);
            return {output.str(), false};
        }
        return {"", true};
    }
    if (command == "SET") {
        if (argc == 3) {
            if (append_record({"SET", tokens[1], tokens[2]})) {
                storage_.set(tokens[1], tokens[2]);
                output << "OK\n";
            }
        } else if (argc == 5 && uppercase(tokens[3]) == "EX") {
            std::int64_t seconds = 0;
            if (!parse_positive_seconds(tokens[4], seconds)) {
                output << "(error) expiry must be a positive integer\n";
            } else {
                std::chrono::system_clock::time_point expires_at;
                if (!expiration_after_seconds(seconds, expires_at)) {
                    output << "(error) expiry is too large\n";
                } else {
                    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
                        expires_at.time_since_epoch()).count();
                    if (append_record({"SET_AT", tokens[1], tokens[2],
                                       std::to_string(milliseconds)})) {
                        storage_.set_expires_at(tokens[1], tokens[2], expires_at);
                        output << "OK\n";
                    }
                }
            }
        } else {
            print_usage(output, command);
        }
    } else if (command == "GET") {
        if (argc != 2) {
            print_usage(output, command);
        } else if (wrong_type(storage_, tokens[1], Storage::ValueType::String)) {
            output << "(error) WRONGTYPE operation against a non-string value\n";
        } else if (const auto value = storage_.get(tokens[1])) {
            output << *value << '\n';
        } else {
            output << "(nil)\n";
        }
    } else if (command == "DEL") {
        if (argc != 2) {
            print_usage(output, command);
        } else if (append_record({"DEL", tokens[1]})) {
            output << (storage_.del(tokens[1]) ? 1 : 0) << '\n';
        }
    } else if (command == "EXISTS") {
        if (argc != 2) {
            print_usage(output, command);
        } else {
            output << (storage_.exists(tokens[1]) ? 1 : 0) << '\n';
        }
    } else if (command == "KEYS") {
        if (argc != 1) {
            print_usage(output, command);
        } else {
            for (const auto& key : storage_.keys()) {
                output << key << '\n';
            }
        }
    } else if (command == "INFO") {
        if (argc != 1) {
            print_usage(output, command);
        } else {
            const auto stats = storage_.statistics();
            output << "version: 0.1.0\n"
                   << "keys: " << stats.keys << '\n'
                   << "strings: " << stats.strings << '\n'
                   << "lists: " << stats.lists << '\n'
                   << "hashes: " << stats.hashes << '\n'
                   << "commands_processed: "
                   << commands_processed_.load(std::memory_order_relaxed) << '\n'
                   << "append_only_log: " << persistence_.path() << '\n';
        }
    } else if (command == "INCR" || command == "DECR") {
        if (argc != 2) {
            print_usage(output, command);
        } else if (wrong_type(storage_, tokens[1], Storage::ValueType::String)) {
            output << "(error) WRONGTYPE operation against a non-string value\n";
        } else if (append_record({command, tokens[1]})) {
            const auto result = storage_.increment(tokens[1], command == "INCR" ? 1 : -1);
            if (result) {
                output << *result << '\n';
            } else {
                output << "(error) value is not an integer or is out of range\n";
            }
        }
    } else if (command == "LPUSH" || command == "RPUSH") {
        if (argc < 3) {
            print_usage(output, command);
        } else if (wrong_type(storage_, tokens[1], Storage::ValueType::List)) {
            output << "(error) WRONGTYPE operation against a non-list value\n";
        } else if (append_record(tokens)) {
            const auto values = tail(tokens, 2);
            const auto result = command == "LPUSH" ? storage_.push_left(tokens[1], values)
                                                   : storage_.push_right(tokens[1], values);
            if (result) {
                output << *result << '\n';
            }
        }
    } else if (command == "LPOP") {
        if (argc != 2) {
            print_usage(output, command);
        } else if (wrong_type(storage_, tokens[1], Storage::ValueType::List)) {
            output << "(error) WRONGTYPE operation against a non-list value\n";
        } else if (append_record({command, tokens[1]})) {
            const auto result = storage_.pop_left(tokens[1]);
            output << (result ? *result : "(nil)") << '\n';
        }
    } else if (command == "LRANGE") {
        if (argc != 4) {
            print_usage(output, command);
        } else if (wrong_type(storage_, tokens[1], Storage::ValueType::List)) {
            output << "(error) WRONGTYPE operation against a non-list value\n";
        } else {
            std::int64_t start = 0;
            std::int64_t stop = 0;
            if (!parse_integer(tokens[2], start) || !parse_integer(tokens[3], stop)) {
                output << "(error) list range indexes must be integers\n";
            } else if (const auto result = storage_.list_range(tokens[1], start, stop)) {
                for (const auto& value : *result) {
                    output << value << '\n';
                }
            }
        }
    } else if (command == "HSET") {
        if (argc != 4) {
            print_usage(output, command);
        } else if (wrong_type(storage_, tokens[1], Storage::ValueType::Hash)) {
            output << "(error) WRONGTYPE operation against a non-hash value\n";
        } else if (append_record(tokens)) {
            const auto result = storage_.hash_set(tokens[1], tokens[2], tokens[3]);
            if (result) {
                output << (*result ? 1 : 0) << '\n';
            }
        }
    } else if (command == "HGET") {
        if (argc != 3) {
            print_usage(output, command);
        } else if (wrong_type(storage_, tokens[1], Storage::ValueType::Hash)) {
            output << "(error) WRONGTYPE operation against a non-hash value\n";
        } else if (const auto value = storage_.hash_get(tokens[1], tokens[2])) {
            output << *value << '\n';
        } else {
            output << "(nil)\n";
        }
    } else if (command == "HDEL") {
        if (argc != 3) {
            print_usage(output, command);
        } else if (wrong_type(storage_, tokens[1], Storage::ValueType::Hash)) {
            output << "(error) WRONGTYPE operation against a non-hash value\n";
        } else if (append_record(tokens)) {
            const auto result = storage_.hash_delete(tokens[1], tokens[2]);
            if (result) {
                output << (*result ? 1 : 0) << '\n';
            }
        }
    } else if (command == "TTL") {
        if (argc != 2) {
            print_usage(output, command);
        } else {
            output << storage_.ttl(tokens[1]) << '\n';
        }
    } else if (command == "PERSIST") {
        if (argc != 2) {
            print_usage(output, command);
        } else if (append_record({"PERSIST", tokens[1]})) {
            output << (storage_.persist(tokens[1]) ? 1 : 0) << '\n';
        }
    } else if (command == "COMPACT") {
        if (argc != 1) {
            print_usage(output, command);
        } else {
            std::vector<std::vector<std::string>> snapshot;
            for (const auto& entry : storage_.snapshot()) {
                if (const auto* value = std::get_if<std::string>(&entry.value)) {
                    if (entry.expires_at) {
                        const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
                            entry.expires_at->time_since_epoch()).count();
                        snapshot.push_back({"SET_AT", entry.key, *value,
                                            std::to_string(milliseconds)});
                    } else {
                        snapshot.push_back({"SET", entry.key, *value});
                    }
                } else if (const auto* list = std::get_if<Storage::List>(&entry.value)) {
                    std::vector<std::string> record{"RPUSH", entry.key};
                    record.insert(record.end(), list->begin(), list->end());
                    snapshot.push_back(std::move(record));
                } else if (const auto* hash = std::get_if<Storage::Hash>(&entry.value)) {
                    for (const auto& field : *hash) {
                        snapshot.push_back({"HSET", entry.key, field.first, field.second});
                    }
                }
                if (!std::holds_alternative<std::string>(entry.value) && entry.expires_at) {
                    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
                        entry.expires_at->time_since_epoch()).count();
                    snapshot.push_back({"EXPIREAT", entry.key, std::to_string(milliseconds)});
                }
            }
            std::string error;
            if (persistence_.compact(snapshot, error)) {
                output << "OK\n";
            } else {
                output << "(error) " << error << '\n';
            }
        }
    } else {
        output << "(error) unknown command '" << tokens.front() << "'\n";
    }
    return {output.str(), false};
}

}  // namespace minikv
