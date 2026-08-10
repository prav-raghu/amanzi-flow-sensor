#pragma once

#include <chrono>
#include <cstdint>
#include <string>

// Small collection of time helpers shared across the agent. Wall-clock time is
// always std::chrono::system_clock (persisted, can jump/be tampered with);
// elapsed-time measurements that must not be affected by clock changes use
// std::chrono::steady_clock instead.
namespace amanzi::util {

using SystemTimePoint = std::chrono::system_clock::time_point;
using SteadyTimePoint = std::chrono::steady_clock::time_point;

// Epoch-millisecond conversions, used for SQLite storage and MQTT payloads.
int64_t toEpochMs(SystemTimePoint tp);
SystemTimePoint fromEpochMs(int64_t ms);

// ISO-8601 UTC timestamp with millisecond precision, e.g. "2026-08-10T02:15:30.123Z".
std::string toIso8601Utc(SystemTimePoint tp);

// Minutes since local midnight (0-1439) for the given timestamp, using the
// process' configured local timezone. Used for quiet-window matching.
int localMinuteOfDay(SystemTimePoint tp);

// Parses an "HH:MM" string (24h) into minutes since midnight (0-1439).
// Throws std::invalid_argument on malformed input.
int parseHhMmToMinuteOfDay(const std::string& hhmm);

// True if `minuteOfDay` falls within the [start, end) window, correctly
// handling windows that wrap past midnight (e.g. start=22:00, end=04:00).
bool minuteOfDayInWindow(int minuteOfDay, int startMinute, int endMinute);

}  // namespace amanzi::util
