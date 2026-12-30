#include "minikv/storage.hpp"

namespace minikv {

void Storage::set(const std::string& key, const std::string& value) {
    values_[key] = value;
}

std::optional<std::string> Storage::get(const std::string& key) const {
    const auto it = values_.find(key);
    if (it == values_.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool Storage::del(const std::string& key) {
    return values_.erase(key) != 0;
}

bool Storage::exists(const std::string& key) const {
    return values_.find(key) != values_.end();
}

std::vector<std::string> Storage::keys() const {
    std::vector<std::string> result;
    result.reserve(values_.size());
    for (const auto& entry : values_) {
        result.push_back(entry.first);
    }
    return result;
}

}  // namespace minikv
