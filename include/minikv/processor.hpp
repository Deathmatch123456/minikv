#pragma once

#include "minikv/persistence.hpp"
#include "minikv/storage.hpp"

#include <mutex>
#include <string>

namespace minikv {

struct CommandResult {
    std::string output;
    bool close_connection = false;
};

class CommandProcessor {
public:
    CommandProcessor(Storage& storage, Persistence& persistence, std::string password = {});
    CommandResult execute_line(const std::string& line, bool& authenticated);

private:
    Storage& storage_;
    Persistence& persistence_;
    std::string password_;
    std::mutex mutex_;
};

}  // namespace minikv
