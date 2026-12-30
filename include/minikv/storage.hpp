#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>
#include <chrono>

namespace minikv {

class Storage {
public:
    void set(const std::string& key, const std::string& value);
    bool set_ex(const std::string& key, const std::string& value, std::int64_t seconds);
    std::optional<std::string> get(const std::string& key) const;
    bool del(const std::string& key);
    bool exists(const std::string& key) const;
    std::vector<std::string> keys() const;
    std::int64_t ttl(const std::string& key) const;
    bool persist(const std::string& key);

private:
    struct Entry {
        std::string value;
        std::optional<std::chrono::system_clock::time_point> expires_at;
    };

    bool is_expired(const Entry& entry) const;
    std::map<std::string, Entry> values_;
};

}  // namespace minikv
