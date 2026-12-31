#include "minikv/logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <mutex>

namespace minikv {
namespace {

std::mutex log_mutex;
LogLevel current_level = LogLevel::Info;

void write_log(LogLevel level, const char* label, const std::string& message) {
    if (level < current_level || current_level == LogLevel::Off) {
        return;
    }
    const auto now = std::chrono::system_clock::now();
    const auto timestamp = std::chrono::system_clock::to_time_t(now);
    std::tm time{};
#ifdef _WIN32
    localtime_s(&time, &timestamp);
#else
    localtime_r(&timestamp, &time);
#endif
    std::lock_guard<std::mutex> lock(log_mutex);
    std::cerr << std::put_time(&time, "%Y-%m-%dT%H:%M:%S") << ' ' << label << ' '
              << message << '\n';
}

}  // namespace

bool set_log_level(const std::string& level) {
    if (level == "debug") {
        current_level = LogLevel::Debug;
    } else if (level == "info") {
        current_level = LogLevel::Info;
    } else if (level == "warn") {
        current_level = LogLevel::Warn;
    } else if (level == "error") {
        current_level = LogLevel::Error;
    } else if (level == "off") {
        current_level = LogLevel::Off;
    } else {
        return false;
    }
    return true;
}

void log_debug(const std::string& message) { write_log(LogLevel::Debug, "DEBUG", message); }
void log_info(const std::string& message) { write_log(LogLevel::Info, "INFO", message); }
void log_warn(const std::string& message) { write_log(LogLevel::Warn, "WARN", message); }
void log_error(const std::string& message) { write_log(LogLevel::Error, "ERROR", message); }

}  // namespace minikv
