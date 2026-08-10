#include <catch2/catch_test_macros.hpp>

#include "util/Clock.hpp"

using namespace amanzi::util;

TEST_CASE("parseHhMmToMinuteOfDay parses valid times", "[clock]") {
    CHECK(parseHhMmToMinuteOfDay("00:00") == 0);
    CHECK(parseHhMmToMinuteOfDay("02:00") == 120);
    CHECK(parseHhMmToMinuteOfDay("23:59") == 1439);
    CHECK(parseHhMmToMinuteOfDay("04:30") == 270);
}

TEST_CASE("parseHhMmToMinuteOfDay rejects malformed input", "[clock]") {
    CHECK_THROWS_AS(parseHhMmToMinuteOfDay("2:00"), std::invalid_argument);
    CHECK_THROWS_AS(parseHhMmToMinuteOfDay("24:00"), std::invalid_argument);
    CHECK_THROWS_AS(parseHhMmToMinuteOfDay("12:60"), std::invalid_argument);
    CHECK_THROWS_AS(parseHhMmToMinuteOfDay("garbage"), std::invalid_argument);
    CHECK_THROWS_AS(parseHhMmToMinuteOfDay(""), std::invalid_argument);
}

TEST_CASE("minuteOfDayInWindow handles a same-day window", "[clock]") {
    // 02:00 - 04:00
    CHECK_FALSE(minuteOfDayInWindow(0, 120, 240));
    CHECK(minuteOfDayInWindow(120, 120, 240));
    CHECK(minuteOfDayInWindow(180, 120, 240));
    CHECK_FALSE(minuteOfDayInWindow(240, 120, 240));
    CHECK_FALSE(minuteOfDayInWindow(1000, 120, 240));
}

TEST_CASE("minuteOfDayInWindow handles a window that wraps past midnight", "[clock]") {
    // 22:00 - 04:00
    CHECK(minuteOfDayInWindow(23 * 60, 22 * 60, 4 * 60));
    CHECK(minuteOfDayInWindow(0, 22 * 60, 4 * 60));
    CHECK(minuteOfDayInWindow(3 * 60 + 59, 22 * 60, 4 * 60));
    CHECK_FALSE(minuteOfDayInWindow(4 * 60, 22 * 60, 4 * 60));
    CHECK_FALSE(minuteOfDayInWindow(12 * 60, 22 * 60, 4 * 60));
}

TEST_CASE("minuteOfDayInWindow: zero-width window never matches", "[clock]") {
    CHECK_FALSE(minuteOfDayInWindow(120, 120, 120));
}

TEST_CASE("epoch millisecond round-trip", "[clock]") {
    const auto now = std::chrono::system_clock::now();
    const auto ms = toEpochMs(now);
    const auto back = fromEpochMs(ms);
    // Round trip through milliseconds truncates sub-ms precision.
    CHECK(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() == ms);
    CHECK(toEpochMs(back) == ms);
}

TEST_CASE("toIso8601Utc formats a known instant", "[clock]") {
    const auto tp = fromEpochMs(1700000000123LL);  // 2023-11-14T22:13:20.123Z
    CHECK(toIso8601Utc(tp) == "2023-11-14T22:13:20.123Z");
}
