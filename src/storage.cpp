#include "minikv/storage.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>

namespace minikv {

void Storage::set(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    values_[key] = Entry{Value{value}, std::nullopt};
}

bool Storage::set_ex(const std::string& key, const std::string& value, std::int64_t seconds) {
    if (seconds <= 0) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = std::chrono::system_clock::now();
    const auto maximum_seconds = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::time_point::max() - now).count();
    if (seconds > maximum_seconds) {
        return false;
    }
    values_[key] = Entry{Value{value}, now + std::chrono::seconds(seconds)};
    return true;
}

void Storage::set_expires_at(const std::string& key, const std::string& value,
                             std::chrono::system_clock::time_point expires_at) {
    std::lock_guard<std::mutex> lock(mutex_);
    values_[key] = Entry{Value{value}, expires_at};
}

std::optional<std::string> Storage::get(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return std::nullopt;
    }
    if (const auto* value = std::get_if<std::string>(&it->second.value)) {
        return *value;
    }
    return std::nullopt;
}

bool Storage::del(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        values_.erase(key);
        return false;
    }
    values_.erase(it);
    return true;
}

bool Storage::exists(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    return it != values_.end() && !is_expired(it->second);
}

std::optional<Storage::ValueType> Storage::type_of(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return std::nullopt;
    }
    if (std::holds_alternative<std::string>(it->second.value)) {
        return ValueType::String;
    }
    if (std::holds_alternative<List>(it->second.value)) {
        return ValueType::List;
    }
    return ValueType::Hash;
}

std::vector<std::string> Storage::keys() const {
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second) || !it->second.expires_at) {
        return false;
    }
    it->second.expires_at.reset();
    return true;
}

bool Storage::set_expiration_at(const std::string& key,
                                std::chrono::system_clock::time_point expires_at) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return false;
    }
    it->second.expires_at = expires_at;
    return true;
}

std::vector<Storage::SnapshotEntry> Storage::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<SnapshotEntry> result;
    result.reserve(values_.size());
    for (const auto& entry : values_) {
        if (!is_expired(entry.second)) {
            result.push_back({entry.first, entry.second.value, entry.second.expires_at});
        }
    }
    return result;
}

Storage::Statistics Storage::statistics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Statistics result;
    for (const auto& entry : values_) {
        if (is_expired(entry.second)) {
            continue;
        }
        ++result.keys;
        if (std::holds_alternative<std::string>(entry.second.value)) {
            ++result.strings;
        } else if (std::holds_alternative<List>(entry.second.value)) {
            ++result.lists;
        } else {
            ++result.hashes;
        }
    }
    return result;
}

std::optional<std::int64_t> Storage::increment(const std::string& key, std::int64_t delta) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    std::int64_t current = 0;
    if (it != values_.end() && !is_expired(it->second)) {
        auto* value = std::get_if<std::string>(&it->second.value);
        if (value == nullptr) {
            return std::nullopt;
        }
        const auto parsed = std::from_chars(value->data(), value->data() + value->size(), current);
        if (parsed.ec != std::errc{} || parsed.ptr != value->data() + value->size()) {
            return std::nullopt;
        }
    }

    if ((delta > 0 && current > std::numeric_limits<std::int64_t>::max() - delta) ||
        (delta < 0 && current < std::numeric_limits<std::int64_t>::min() - delta)) {
        return std::nullopt;
    }
    const auto next = current + delta;
    if (it == values_.end() || is_expired(it->second)) {
        values_[key] = Entry{Value{std::to_string(next)}, std::nullopt};
    } else {
        it->second.value = std::to_string(next);
    }
    return next;
}

std::optional<std::size_t> Storage::push_left(const std::string& key,
                                              const std::vector<std::string>& values) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        it = values_.insert_or_assign(key, Entry{Value{List{}}, std::nullopt}).first;
    }
    auto* list = std::get_if<List>(&it->second.value);
    if (list == nullptr) {
        return std::nullopt;
    }
    for (const auto& value : values) {
        list->push_front(value);
    }
    return list->size();
}

std::optional<std::size_t> Storage::push_right(const std::string& key,
                                               const std::vector<std::string>& values) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        it = values_.insert_or_assign(key, Entry{Value{List{}}, std::nullopt}).first;
    }
    auto* list = std::get_if<List>(&it->second.value);
    if (list == nullptr) {
        return std::nullopt;
    }
    for (const auto& value : values) {
        list->push_back(value);
    }
    return list->size();
}

std::optional<std::string> Storage::pop_left(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return std::nullopt;
    }
    auto* list = std::get_if<List>(&it->second.value);
    if (list == nullptr || list->empty()) {
        return std::nullopt;
    }
    auto value = std::move(list->front());
    list->pop_front();
    if (list->empty()) {
        values_.erase(it);
    }
    return value;
}

std::optional<std::vector<std::string>> Storage::list_range(const std::string& key,
                                                            std::int64_t start,
                                                            std::int64_t stop) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return std::vector<std::string>{};
    }
    const auto* list = std::get_if<List>(&it->second.value);
    if (list == nullptr) {
        return std::nullopt;
    }
    const auto size = static_cast<std::int64_t>(list->size());
    if (start < 0) {
        start += size;
    }
    if (stop < 0) {
        stop += size;
    }
    start = std::max<std::int64_t>(start, 0);
    stop = std::min<std::int64_t>(stop, size - 1);
    std::vector<std::string> result;
    if (start > stop || start >= size || stop < 0) {
        return result;
    }
    for (auto index = start; index <= stop; ++index) {
        result.push_back((*list)[static_cast<std::size_t>(index)]);
    }
    return result;
}

std::optional<bool> Storage::hash_set(const std::string& key, const std::string& field,
                                      const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        it = values_.insert_or_assign(key, Entry{Value{Hash{}}, std::nullopt}).first;
    }
    auto* hash = std::get_if<Hash>(&it->second.value);
    if (hash == nullptr) {
        return std::nullopt;
    }
    return hash->insert_or_assign(field, value).second;
}

std::optional<std::string> Storage::hash_get(const std::string& key,
                                             const std::string& field) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return std::nullopt;
    }
    const auto* hash = std::get_if<Hash>(&it->second.value);
    if (hash == nullptr) {
        return std::nullopt;
    }
    const auto field_it = hash->find(field);
    if (field_it == hash->end()) {
        return std::nullopt;
    }
    return field_it->second;
}

std::optional<bool> Storage::hash_delete(const std::string& key, const std::string& field) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = values_.find(key);
    if (it == values_.end() || is_expired(it->second)) {
        return false;
    }
    auto* hash = std::get_if<Hash>(&it->second.value);
    if (hash == nullptr) {
        return std::nullopt;
    }
    const bool removed = hash->erase(field) != 0;
    if (hash->empty()) {
        values_.erase(it);
    }
    return removed;
}

bool Storage::is_expired(const Entry& entry) const {
    return entry.expires_at && *entry.expires_at <= std::chrono::system_clock::now();
}

}  // namespace minikv
