#include <catch2/catch_test_macros.hpp>

#include "detection/SustainedConditionTracker.hpp"

using namespace amanzi::detection;
using namespace std::chrono_literals;

namespace {
amanzi::util::SystemTimePoint t(int seconds) {
    return amanzi::util::SystemTimePoint(std::chrono::seconds(seconds));
}
}  // namespace

TEST_CASE("fires BecameActive exactly once minSustained seconds after the condition starts", "[tracker]") {
    SustainedConditionTracker tracker(10s);

    CHECK(tracker.update(true, t(0)) == Edge::None);
    CHECK(tracker.update(true, t(5)) == Edge::None);
    CHECK(tracker.update(true, t(9)) == Edge::None);
    CHECK_FALSE(tracker.active());
    CHECK(tracker.update(true, t(10)) == Edge::BecameActive);
    CHECK(tracker.active());
    // Stays active, but does not fire again while the condition holds.
    CHECK(tracker.update(true, t(11)) == Edge::None);
    CHECK(tracker.update(true, t(100)) == Edge::None);
}

TEST_CASE("a gap in the condition resets the sustained timer", "[tracker]") {
    SustainedConditionTracker tracker(10s);

    CHECK(tracker.update(true, t(0)) == Edge::None);
    CHECK(tracker.update(true, t(8)) == Edge::None);
    CHECK(tracker.update(false, t(9)) == Edge::None);  // never became active, so no BecameInactive
    CHECK(tracker.update(true, t(10)) == Edge::None);  // restarts the clock from t=10
    CHECK(tracker.update(true, t(19)) == Edge::None);
    CHECK(tracker.update(true, t(20)) == Edge::BecameActive);
}

TEST_CASE("fires BecameInactive exactly once when an active condition clears", "[tracker]") {
    SustainedConditionTracker tracker(10s);
    tracker.update(true, t(0));
    REQUIRE(tracker.update(true, t(10)) == Edge::BecameActive);

    CHECK(tracker.update(false, t(15)) == Edge::BecameInactive);
    CHECK_FALSE(tracker.active());
    CHECK(tracker.update(false, t(16)) == Edge::None);
}

TEST_CASE("reset() clears all state", "[tracker]") {
    SustainedConditionTracker tracker(10s);
    tracker.update(true, t(0));
    REQUIRE(tracker.update(true, t(10)) == Edge::BecameActive);

    tracker.reset();
    CHECK_FALSE(tracker.active());
    // Needs the full sustained window again from scratch.
    CHECK(tracker.update(true, t(11)) == Edge::None);
    CHECK(tracker.update(true, t(20)) == Edge::None);
    CHECK(tracker.update(true, t(21)) == Edge::BecameActive);
}

TEST_CASE("condition met exactly at the boundary counts as sustained", "[tracker]") {
    SustainedConditionTracker tracker(10s);
    tracker.update(true, t(0));
    CHECK(tracker.update(true, t(10)) == Edge::BecameActive);
}
