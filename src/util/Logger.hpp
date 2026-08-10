#pragma once

#include <string>

// Minimal leveled logger to stderr. Deliberately small: the agent's real
// audit trail is the SQLite buffer (readings + alerts survive restarts and
// ship to MQTT); this logger is for operator-facing diagnostics only.
namespace amanzi::util {

enum class LogLevel { Debug, Info, Warning, Error };

void setLogLevel(LogLevel level);
void logMessage(LogLevel level, const std::string& msg);

inline void logDebug(const std::string& msg) { logMessage(LogLevel::Debug, msg); }
inline void logInfo(const std::string& msg) { logMessage(LogLevel::Info, msg); }
inline void logWarning(const std::string& msg) { logMessage(LogLevel::Warning, msg); }
inline void logError(const std::string& msg) { logMessage(LogLevel::Error, msg); }

}  // namespace amanzi::util
