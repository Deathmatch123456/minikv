#include "minikv/storage.hpp"

#include <cstdint>

namespace minikv {

void Storage::set(const std::string& key, const std::string& value) {
    values_[key] = Entry{value, std::nullopt};
}

bool Storage::set_ex(const std::string& key, const std::string& value, std::int64_t seconds) {
    if (seconds <= 0) {
        return false;
    }
    set_expires_at(key, value, std::chrono::system_clock::now() + std::chrono::seconds(seconds));
    return true;
}

void Storage::set_expires_at(const std::string& key, const std::string& value,
                             std::chrono::system_clock::time_point expires_at) {
    values_[key] = Entry{value, expires_at};
}

std::optional<std::string> Storage::get(const std::string& key) const {
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return std::nullopt;
    }
    return it->second.value;
}

bool Storage::del(const std::string& key) {
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        values_.erase(key);
        return false;
    }
    values_.erase(it);
    return true;
}

bool Storage::exists(const std::string& key) const {
    auto it = values_.find(key);
    return it != values_.end() && !is_expired(it->second);
}

std::vector<std::string> Storage::keys() const {
    std::vector<std::string> result;
    result.reserve(values_.size());
    for (const auto& entry : values_) {
        if (!is_expired(entry.second)) {
            result.push_back(entry.first);
        }
    }
    return result;
}

std::int64_t Storage::ttl(const std::string& key) const {
    const auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return -2;
    }
    if (!it->second.expires_at) {
        return -1;
    }
    return std::chrono::duration_cast<std::chrono::seconds>(
        *it->second.expires_at - std::chrono::system_clock::now()).count();
}

bool Storage::persist(const std::string& key) {
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second) || !it->second.expires_at) {
        return false;
    }
    it->second.expires_at.reset();
    return true;
}

std::vector<Storage::SnapshotEntry> Storage::snapshot() const {
    std::vector<SnapshotEntry> result;
    result.reserve(values_.size());
    for (const auto& entry : values_) {
        if (!is_expired(entry.second)) {
            result.push_back({entry.first, entry.second.value, entry.second.expires_at});
        }
    }
    return result;
}

bool Storage::is_expired(const Entry& entry) const {
    return entry.expires_at && *entry.expires_at <= std::chrono::system_clock::now();
}

}  // namespace minikv
