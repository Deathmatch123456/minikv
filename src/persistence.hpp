#pragma once

#include <string>
#include <vector>

namespace minikv {

class Persistence {
public:
    // With fsync on, every write is forced to disk before it is reported as saved.
    explicit Persistence(std::string path, bool fsync = false);

    const std::string& path() const noexcept;
    bool append(const std::vector<std::string>& command, std::string& error) const;
    bool compact(const std::vector<std::vector<std::string>>& snapshot,
                 std::string& error) const;
    std::vector<std::vector<std::string>> replay() const;

private:
    std::string path_;
    bool fsync_;
};

}  // namespace minikv
