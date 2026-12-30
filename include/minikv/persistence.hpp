#pragma once

#include <string>
#include <vector>

namespace minikv {

class Persistence {
public:
    explicit Persistence(std::string path);

    const std::string& path() const noexcept;
    bool append(const std::vector<std::string>& command, std::string& error) const;
    bool compact(const std::vector<std::vector<std::string>>& snapshot,
                 std::string& error) const;
    std::vector<std::vector<std::string>> replay() const;

private:
    std::string path_;
};

}  // namespace minikv
