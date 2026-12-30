#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>
#include <chrono>

namespace minikv {

class Storage {
public:
    struct SnapshotEntry {
        std::string key;
        std::string value;
        std::optional<std::chrono::system_clock::time_point> expires_at;
    };

    void set(const std::string& key, const std::string& value);
    bool set_ex(const std::string& key, const std::string& value, std::int64_t seconds);
    void set_expires_at(const std::string& key, const std::string& value,
                        std::chrono::system_clock::time_point expires_at);
    std::optional<std::string> get(const std::string& key) const;
    bool del(const std::string& key);
    bool exists(const std::string& key) const;
    std::vector<std::string> keys() const;
    std::int64_t ttl(const std::string& key) const;
    bool persist(const std::string& key);
    std::vector<SnapshotEntry> snapshot() const;

private:
    struct Entry {
        std::string value;
        std::optional<std::chrono::system_clock::time_point> expires_at;
    };

    bool is_expired(const Entry& entry) const;
    std::map<std::string, Entry> values_;
};

}  // namespace minikv
