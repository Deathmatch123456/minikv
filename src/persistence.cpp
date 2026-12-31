#include "minikv/persistence.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace minikv {
namespace {

std::string encode(const std::vector<std::string>& command) {
    std::ostringstream line;
    line << command.size();
    for (const auto& token : command) {
        line << '\t';
        for (unsigned char byte : token) {
            line << std::hex << std::setw(2) << std::setfill('0')
                 << static_cast<unsigned int>(byte);
        }
        line << std::dec;
    }
    line << '\n';
    return line.str();
}

bool decode(const std::string& line, std::vector<std::string>& command) {
    const auto first_tab = line.find('\t');
    const auto count_text = line.substr(0, first_tab);
    std::size_t count = 0;
    try {
        std::size_t consumed = 0;
        count = std::stoul(count_text, &consumed);
        if (consumed != count_text.size()) {
            return false;
        }
    } catch (const std::exception&) {
        return false;
    }

    command.clear();
    std::size_t offset = first_tab == std::string::npos ? line.size() : first_tab + 1;
    while (offset <= line.size() && command.size() < count) {
        const auto next_tab = line.find('\t', offset);
        const auto end = next_tab == std::string::npos ? line.size() : next_tab;
        const auto hex = line.substr(offset, end - offset);
        if (hex.size() % 2 != 0) {
            return false;
        }
        std::string token;
        token.reserve(hex.size() / 2);
        for (std::size_t i = 0; i < hex.size(); i += 2) {
            unsigned int byte = 0;
            std::istringstream input(hex.substr(i, 2));
            input >> std::hex >> byte;
            if (!input || !input.eof()) {
                return false;
            }
            token.push_back(static_cast<char>(byte));
        }
        command.push_back(std::move(token));
        if (next_tab == std::string::npos) {
            offset = line.size() + 1;
        } else {
            offset = next_tab + 1;
        }
    }
    return command.size() == count && offset > line.size();
}

void write_commands(std::ofstream& output,
                    const std::vector<std::vector<std::string>>& commands) {
    for (const auto& command : commands) {
        output << encode(command);
    }
}

}  // namespace

Persistence::Persistence(std::string path) : path_(std::move(path)) {}

const std::string& Persistence::path() const noexcept {
    return path_;
}

bool Persistence::append(const std::vector<std::string>& command, std::string& error) const {
    std::ofstream output(path_, std::ios::binary | std::ios::app);
    if (!output) {
        error = "cannot open append-only log '" + path_ + "'";
        return false;
    }
    output << encode(command);
    output.flush();
    if (!output) {
        error = "failed to write append-only log '" + path_ + "'";
        return false;
    }
    return true;
}

bool Persistence::compact(const std::vector<std::vector<std::string>>& snapshot,
                          std::string& error) const {
    const auto temporary = path_ + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            error = "cannot create compacted log '" + temporary + "'";
            return false;
        }
        write_commands(output, snapshot);
        output.flush();
        if (!output) {
            error = "failed to write compacted log '" + temporary + "'";
            return false;
        }
    }

    std::error_code ec;
#ifdef _WIN32
    const auto replaced = MoveFileExW(std::filesystem::path(temporary).c_str(),
                                      std::filesystem::path(path_).c_str(),
                                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!replaced) {
        ec = std::error_code(static_cast<int>(GetLastError()), std::system_category());
    }
#else
    std::filesystem::rename(temporary, path_, ec);
#endif
    if (ec) {
        std::filesystem::remove(temporary);
        error = "cannot replace append-only log '" + path_ + "': " + ec.message();
        return false;
    }
    return true;
}

std::vector<std::vector<std::string>> Persistence::replay() const {
    std::ifstream input(path_, std::ios::binary);
    if (!input) {
        if (!std::filesystem::exists(path_)) {
            return {};
        }
        throw std::runtime_error("cannot read append-only log '" + path_ + "'");
    }

    std::vector<std::vector<std::string>> commands;
    std::string line;
    std::uintmax_t complete_bytes = 0;
    bool incomplete_tail = false;
    while (std::getline(input, line)) {
        if (input.eof()) {
            incomplete_tail = true;
            break;
        }
        complete_bytes += line.size() + 1;
        std::vector<std::string> command;
        if (!decode(line, command)) {
            throw std::runtime_error("invalid complete record in append-only log '" + path_ + "'");
        }
        commands.push_back(std::move(command));
    }
    if (input.bad()) {
        throw std::runtime_error("failed while reading append-only log '" + path_ + "'");
    }
    input.close();
    // Cut off a half-written record so later appends do not join onto it.
    if (incomplete_tail) {
        std::filesystem::resize_file(path_, complete_bytes);
    }
    return commands;
}

}  // namespace minikv
