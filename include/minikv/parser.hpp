#pragma once

#include <string>
#include <vector>

namespace minikv {

struct ParseResult {
    std::vector<std::string> tokens;
    std::string error;

    explicit operator bool() const noexcept { return error.empty(); }
};

ParseResult parse_command(const std::string& line);

}  // namespace minikv
