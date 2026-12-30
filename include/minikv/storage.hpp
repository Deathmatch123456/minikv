#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace minikv {

class Storage {
public:
    void set(const std::string& key, const std::string& value);
    std::optional<std::string> get(const std::string& key) const;
    bool del(const std::string& key);
    bool exists(const std::string& key) const;
    std::vector<std::string> keys() const;

private:
    std::map<std::string, std::string> values_;
};

}  // namespace minikv
