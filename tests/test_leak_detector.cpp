#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <ctime>

#include "detection/LeakDetector.hpp"

using namespace amanzi::detection;
using amanzi::config::LeakDetectionConfig;

namespace {

// Force a deterministic timezone so localMinuteOfDay() behaves predictably
// in CI regardless of the host's configured TZ.
struct ForceUtc {
    ForceUtc() {
        setenv("TZ", "UTC", 1);
        tzset();
    }
} g_forceUtc;

// Timestamps expressed as an hour/minute of day, anchored at the Unix
// epoch (1970-01-01 UTC) purely so "hh:mm" maps directly onto epoch
// seconds - the date itself is irrelevant to LeakDetector.
amanzi::util::SystemTimePoint atTime(int hh, int mm, int ss = 0) {
    return amanzi::util::SystemTimePoint(std::chrono::seconds(hh * 3600 + mm * 60 + ss));
}

amanzi::buffer::Reading readingAt(int hh, int mm, double lpm) {
    amanzi::buffer::Reading r;
    r.timestamp = atTime(hh, mm);
    r.flow_lpm = lpm;
    return r;
}

LeakDetectionConfig defaultCfg() {
    LeakDetectionConfig cfg;
    cfg.quiet_window_start = "02:00";
    cfg.quiet_window_end = "04:00";
    cfg.min_flow_lpm = 0.5;
    cfg.min_sustained_seconds = 300;  // 5 minutes
    return cfg;
}

}  // namespace

TEST_CASE("fires a leak alert after sustained flow through the quiet window", "[leak]") {
    LeakDetector detector(defaultCfg());

    for (int minute = 0; minute < 5; ++minute) {
        auto alert = detector.update(readingAt(2, minute, 1.0));
        CHECK_FALSE(alert.has_value());
    }
    auto alert = detector.update(readingAt(2, 5, 1.0));
    REQUIRE(alert.has_value());
    CHECK(alert->type == amanzi::buffer::AlertType::Leak);
    CHECK(alert->subtype == "sustained_quiet_window_flow");
    CHECK(alert->severity == amanzi::buffer::Severity::Warning);
}

TEST_CASE("does not fire outside the quiet window even with high sustained flow", "[leak]") {
    LeakDetector detector(defaultCfg());
    for (int minute = 0; minute < 10; ++minute) {
        auto alert = detector.update(readingAt(12, minute, 5.0));
        CHECK_FALSE(alert.has_value());
    }
}

TEST_CASE("does not fire for flow at or below min_flow_lpm", "[leak]") {
    LeakDetector detector(defaultCfg());
    for (int minute = 0; minute < 10; ++minute) {
        auto alert = detector.update(readingAt(2, minute, 0.5));
        CHECK_FALSE(alert.has_value());
    }
}

TEST_CASE("condition must be uninterrupted: a zero-flow gap resets the timer", "[leak]") {
    LeakDetector detector(defaultCfg());
    detector.update(readingAt(2, 0, 1.0));
    detector.update(readingAt(2, 3, 1.0));
    auto gap = detector.update(readingAt(2, 4, 0.0));
    CHECK_FALSE(gap.has_value());  // never became active
    // Restart from t=2:05; needs another full 5 minutes.
    for (int minute = 5; minute < 10; ++minute) {
        CHECK_FALSE(detector.update(readingAt(2, minute, 1.0)).has_value());
    }
    CHECK(detector.update(readingAt(2, 10, 1.0)).has_value());
}

TEST_CASE("window ending before the sustain threshold suppresses the alert", "[leak]") {
    LeakDetectionConfig cfg = defaultCfg();
    cfg.quiet_window_start = "02:00";
    cfg.quiet_window_end = "02:03";  // narrower than min_sustained_seconds
    LeakDetector detector(cfg);

    CHECK_FALSE(detector.update(readingAt(2, 0, 1.0)).has_value());
    CHECK_FALSE(detector.update(readingAt(2, 1, 1.0)).has_value());
    CHECK_FALSE(detector.update(readingAt(2, 2, 1.0)).has_value());
    // Window has ended; even continued high flow outside it must not fire.
    CHECK_FALSE(detector.update(readingAt(2, 5, 1.0)).has_value());
    CHECK_FALSE(detector.update(readingAt(2, 10, 1.0)).has_value());
}

TEST_CASE("fires a cleared alert once flow drops after an active leak", "[leak]") {
    LeakDetector detector(defaultCfg());
    for (int minute = 0; minute <= 5; ++minute) {
        detector.update(readingAt(2, minute, 1.0));
    }
    auto cleared = detector.update(readingAt(2, 6, 0.0));
    REQUIRE(cleared.has_value());
    CHECK(cleared->subtype == "sustained_quiet_window_flow_cleared");
    CHECK(cleared->severity == amanzi::buffer::Severity::Info);

    // No repeated "cleared" alerts while it stays cleared.
    CHECK_FALSE(detector.update(readingAt(2, 7, 0.0)).has_value());
}
