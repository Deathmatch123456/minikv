#pragma once

#include <map>
#include <deque>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <variant>
#include <vector>
#include <chrono>

namespace minikv {

class Storage {
public:
    enum class ValueType { String, List, Hash };

    using List = std::deque<std::string>;
    using Hash = std::map<std::string, std::string>;
    using Value = std::variant<std::string, List, Hash>;

    struct Statistics {
        std::size_t keys = 0;
        std::size_t strings = 0;
        std::size_t lists = 0;
        std::size_t hashes = 0;
    };

    struct SnapshotEntry {
        std::string key;
        Value value;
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
    std::optional<ValueType> type_of(const std::string& key) const;
    std::int64_t ttl(const std::string& key) const;
    bool persist(const std::string& key);
    bool set_expiration_at(const std::string& key,
                           std::chrono::system_clock::time_point expires_at);
    std::vector<SnapshotEntry> snapshot() const;
    Statistics statistics() const;

    std::optional<std::int64_t> increment(const std::string& key, std::int64_t delta);
    std::optional<std::size_t> push_left(const std::string& key,
                                         const std::vector<std::string>& values);
    std::optional<std::size_t> push_right(const std::string& key,
                                          const std::vector<std::string>& values);
    std::optional<std::string> pop_left(const std::string& key);
    std::optional<std::vector<std::string>> list_range(const std::string& key,
                                                       std::int64_t start,
                                                       std::int64_t stop) const;
    std::optional<bool> hash_set(const std::string& key, const std::string& field,
                                 const std::string& value);
    std::optional<std::string> hash_get(const std::string& key,
                                        const std::string& field) const;
    std::optional<bool> hash_delete(const std::string& key, const std::string& field);

private:
    struct Entry {
        Value value;
        std::optional<std::chrono::system_clock::time_point> expires_at;
    };

    bool is_expired(const Entry& entry) const;
    mutable std::mutex mutex_;
    std::map<std::string, Entry> values_;
};

}  // namespace minikv
