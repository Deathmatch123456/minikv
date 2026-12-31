#pragma once

#include <string>

namespace minikv {

enum class LogLevel { Debug, Info, Warn, Error, Off };

bool set_log_level(const std::string& level);
void log_debug(const std::string& message);
void log_info(const std::string& message);
void log_warn(const std::string& message);
void log_error(const std::string& message);

}  // namespace minikv
