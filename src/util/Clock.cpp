#include "util/Clock.hpp"

#include <cstdio>
#include <ctime>
#include <stdexcept>

namespace amanzi::util {

int64_t toEpochMs(SystemTimePoint tp) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(tp.time_since_epoch()).count();
}

SystemTimePoint fromEpochMs(int64_t ms) {
    return SystemTimePoint(std::chrono::milliseconds(ms));
}

std::string toIso8601Utc(SystemTimePoint tp) {
    const int64_t ms = toEpochMs(tp);
    const std::time_t seconds = static_cast<std::time_t>(ms / 1000);
    const int millis = static_cast<int>(((ms % 1000) + 1000) % 1000);

    std::tm tmUtc{};
    gmtime_r(&seconds, &tmUtc);

    char buf[64];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", tmUtc.tm_year + 1900,
                  tmUtc.tm_mon + 1, tmUtc.tm_mday, tmUtc.tm_hour, tmUtc.tm_min, tmUtc.tm_sec,
                  millis);
    return std::string(buf);
}

int localMinuteOfDay(SystemTimePoint tp) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(tp);
    std::tm tmLocal{};
    localtime_r(&seconds, &tmLocal);
    return tmLocal.tm_hour * 60 + tmLocal.tm_min;
}

int parseHhMmToMinuteOfDay(const std::string& hhmm) {
    int hh = 0;
    int mm = 0;
    if (hhmm.size() != 5 || hhmm[2] != ':' || std::sscanf(hhmm.c_str(), "%d:%d", &hh, &mm) != 2) {
        throw std::invalid_argument("expected time in HH:MM format, got '" + hhmm + "'");
    }
    if (hh < 0 || hh > 23 || mm < 0 || mm > 59) {
        throw std::invalid_argument("time out of range in '" + hhmm + "'");
    }
    return hh * 60 + mm;
}

bool minuteOfDayInWindow(int minuteOfDay, int startMinute, int endMinute) {
    if (startMinute == endMinute) {
        // Zero-width window never matches; a 24h window should be expressed
        // as e.g. 00:00-23:59 explicitly rather than start == end.
        return false;
    }
    if (startMinute < endMinute) {
        return minuteOfDay >= startMinute && minuteOfDay < endMinute;
    }
    // Window wraps past midnight, e.g. 22:00 -> 04:00.
    return minuteOfDay >= startMinute || minuteOfDay < endMinute;
}

}  // namespace amanzi::util
