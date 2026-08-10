#include <catch2/catch_test_macros.hpp>

#include "detection/RollingBaseline.hpp"

using namespace amanzi::detection;
using namespace std::chrono_literals;

namespace {
amanzi::buffer::Reading reading(int seconds, double lpm) {
    amanzi::buffer::Reading r;
    r.timestamp = amanzi::util::SystemTimePoint(std::chrono::seconds(seconds));
    r.flow_lpm = lpm;
    return r;
}
}  // namespace

TEST_CASE("with no samples, baseline is the configured floor", "[baseline]") {
    RollingBaseline baseline(600s, 1.0);
    CHECK(baseline.value() == 1.0);
}

TEST_CASE("baseline is the average of active (above-floor) samples", "[baseline]") {
    RollingBaseline baseline(600s, 1.0);
    baseline.addReading(reading(0, 2.0));
    baseline.addReading(reading(1, 4.0));
    baseline.addReading(reading(2, 0.0));  // below floor, excluded from the average
    CHECK(baseline.value() == 3.0);
}

TEST_CASE("baseline falls back to the floor when only idle samples are present", "[baseline]") {
    RollingBaseline baseline(600s, 1.0);
    baseline.addReading(reading(0, 0.0));
    baseline.addReading(reading(1, 0.5));
    CHECK(baseline.value() == 1.0);
}

TEST_CASE("samples older than the window are trimmed", "[baseline]") {
    RollingBaseline baseline(std::chrono::seconds(100), 1.0);
    baseline.addReading(reading(0, 5.0));
    // Advances "now" past the window - the t=0 sample should drop out.
    baseline.addReading(reading(150, 3.0));
    CHECK(baseline.value() == 3.0);
}

TEST_CASE("reset() clears accumulated samples", "[baseline]") {
    RollingBaseline baseline(600s, 1.0);
    baseline.addReading(reading(0, 5.0));
    baseline.reset();
    CHECK(baseline.value() == 1.0);
}
