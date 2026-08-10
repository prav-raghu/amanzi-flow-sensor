#include "util/Logger.hpp"

#include <atomic>
#include <cstdio>

#include "util/Clock.hpp"

namespace amanzi::util {
namespace {
std::atomic<LogLevel> g_level{LogLevel::Info};

const char* levelName(LogLevel level) {
    switch (level) {
        case LogLevel::Debug:
            return "DEBUG";
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warning:
            return "WARN";
        case LogLevel::Error:
            return "ERROR";
    }
    return "?";
}
}  // namespace

void setLogLevel(LogLevel level) { g_level.store(level); }

void logMessage(LogLevel level, const std::string& msg) {
    if (static_cast<int>(level) < static_cast<int>(g_level.load())) {
        return;
    }
    const auto ts = toIso8601Utc(std::chrono::system_clock::now());
    std::fprintf(stderr, "%s [%s] %s\n", ts.c_str(), levelName(level), msg.c_str());
}

}  // namespace amanzi::util
