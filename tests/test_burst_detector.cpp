#include <catch2/catch_test_macros.hpp>

#include "detection/BurstDetector.hpp"

using namespace amanzi::detection;
using amanzi::config::BurstDetectionConfig;

namespace {

amanzi::util::SystemTimePoint t(int seconds) {
    return amanzi::util::SystemTimePoint(std::chrono::seconds(seconds));
}

amanzi::buffer::Reading reading(int seconds, double lpm) {
    amanzi::buffer::Reading r;
    r.timestamp = t(seconds);
    r.flow_lpm = lpm;
    return r;
}

BurstDetectionConfig defaultCfg() {
    BurstDetectionConfig cfg;
    cfg.baseline_window_minutes = 15;
    cfg.burst_multiplier = 3.0;
    cfg.min_baseline_lpm = 1.0;
    cfg.min_consecutive_seconds = 10;
    return cfg;
}

}  // namespace

TEST_CASE("with no history, baseline/threshold use the configured floor", "[burst]") {
    BurstDetector detector(defaultCfg());
    CHECK(detector.currentBaseline() == 1.0);
    CHECK(detector.currentThreshold() == 3.0);
}

TEST_CASE("normal flow settles the baseline and never fires", "[burst]") {
    BurstDetector detector(defaultCfg());
    for (int s = 0; s < 10; ++s) {
        CHECK_FALSE(detector.update(reading(s, 2.0)).has_value());
    }
    CHECK(detector.currentBaseline() == 2.0);
}

TEST_CASE("fires a burst alert after sustained flow above the baseline threshold", "[burst]") {
    BurstDetector detector(defaultCfg());
    // Settle a baseline of 2.0 L/min -> threshold = 6.0 L/min.
    for (int s = 0; s < 5; ++s) {
        detector.update(reading(s, 2.0));
    }
    REQUIRE(detector.currentBaseline() == 2.0);
    REQUIRE(detector.currentThreshold() == 6.0);

    for (int s = 5; s < 15; ++s) {
        auto alert = detector.update(reading(s, 20.0));
        CHECK_FALSE(alert.has_value());
    }
    auto alert = detector.update(reading(15, 20.0));
    REQUIRE(alert.has_value());
    CHECK(alert->type == amanzi::buffer::AlertType::Burst);
    CHECK(alert->subtype == "flow_spike");
    CHECK(alert->severity == amanzi::buffer::Severity::Critical);
    CHECK(alert->value == 20.0);
    CHECK(alert->threshold == 6.0);
}

TEST_CASE("the baseline is frozen while flow is elevated, so a burst can't mask itself", "[burst]") {
    BurstDetector detector(defaultCfg());
    for (int s = 0; s < 5; ++s) detector.update(reading(s, 2.0));
    REQUIRE(detector.currentBaseline() == 2.0);

    for (int s = 5; s <= 15; ++s) {
        detector.update(reading(s, 20.0));
    }
    // Baseline must not have drifted up towards the burst's own flow rate.
    CHECK(detector.currentBaseline() == 2.0);
}

TEST_CASE("fires a cleared alert once flow drops back below threshold", "[burst]") {
    BurstDetector detector(defaultCfg());
    for (int s = 0; s < 5; ++s) detector.update(reading(s, 2.0));
    for (int s = 5; s < 15; ++s) detector.update(reading(s, 20.0));
    REQUIRE(detector.update(reading(15, 20.0)).has_value());  // becomes active

    auto cleared = detector.update(reading(16, 2.0));
    REQUIRE(cleared.has_value());
    CHECK(cleared->subtype == "flow_spike_cleared");
    CHECK(cleared->severity == amanzi::buffer::Severity::Info);

    // No repeat while it stays cleared.
    CHECK_FALSE(detector.update(reading(17, 2.0)).has_value());
}

TEST_CASE("an interrupted spike (drops back down before min_consecutive_seconds) does not fire", "[burst]") {
    BurstDetector detector(defaultCfg());
    for (int s = 0; s < 5; ++s) detector.update(reading(s, 2.0));

    for (int s = 5; s < 12; ++s) {
        CHECK_FALSE(detector.update(reading(s, 20.0)).has_value());
    }
    // Drops back to normal before the 10s sustain requirement is met.
    CHECK_FALSE(detector.update(reading(12, 2.0)).has_value());

    // Restart the ramp; still needs a fresh full 10s.
    for (int s = 13; s < 23; ++s) {
        CHECK_FALSE(detector.update(reading(s, 20.0)).has_value());
    }
    CHECK(detector.update(reading(23, 20.0)).has_value());
}
