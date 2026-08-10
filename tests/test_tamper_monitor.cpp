#include <catch2/catch_test_macros.hpp>

#include "buffer/ReadingBuffer.hpp"
#include "tamper/SimulatedGpioInput.hpp"
#include "tamper/TamperMonitor.hpp"

using namespace amanzi::tamper;
using namespace amanzi::buffer;
using amanzi::util::SystemTimePoint;

namespace {
SystemTimePoint t(int seconds) { return SystemTimePoint(std::chrono::seconds(seconds)); }

amanzi::config::TamperConfig defaultCfg() {
    amanzi::config::TamperConfig cfg;
    cfg.power_gap_threshold_s = 600;
    cfg.clock_rollback_tolerance_s = 5;
    return cfg;
}

bool hasSubtype(const std::vector<Alert>& alerts, const std::string& subtype) {
    for (const auto& a : alerts) {
        if (a.subtype == subtype) return true;
    }
    return false;
}
}  // namespace

TEST_CASE("checkOnStartup raises nothing on a device's very first run", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    TamperMonitor monitor(defaultCfg(), nullptr, nullptr, buffer);

    auto alerts = monitor.checkOnStartup(t(1000));
    CHECK(alerts.empty());
    // State should now be seeded for the next restart's comparison.
    auto seen = buffer.getState("last_seen_wall_clock_ms");
    REQUIRE(seen.has_value());
}

TEST_CASE("checkOnStartup does not fire for a gap under the threshold", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    buffer.setState("last_seen_wall_clock_ms", std::to_string(amanzi::util::toEpochMs(t(0))));
    TamperMonitor monitor(defaultCfg(), nullptr, nullptr, buffer);

    auto alerts = monitor.checkOnStartup(t(300));  // 300s gap, threshold is 600s
    CHECK(alerts.empty());
}

TEST_CASE("checkOnStartup raises power_gap for an unexplained gap over the threshold", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    buffer.setState("last_seen_wall_clock_ms", std::to_string(amanzi::util::toEpochMs(t(0))));
    TamperMonitor monitor(defaultCfg(), nullptr, nullptr, buffer);

    auto alerts = monitor.checkOnStartup(t(1000));  // 1000s gap
    REQUIRE(alerts.size() == 1);
    CHECK(alerts[0].type == AlertType::Tamper);
    CHECK(alerts[0].subtype == "power_gap");
    CHECK(alerts[0].severity == Severity::Warning);
    CHECK(alerts[0].value == 1000.0);
}

TEST_CASE("checkOnStartup raises clock_rollback when now is behind the last-seen timestamp", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    buffer.setState("last_seen_wall_clock_ms", std::to_string(amanzi::util::toEpochMs(t(1000))));
    TamperMonitor monitor(defaultCfg(), nullptr, nullptr, buffer);

    auto alerts = monitor.checkOnStartup(t(0));  // clock appears to have gone backwards 1000s
    REQUIRE(alerts.size() == 1);
    CHECK(alerts[0].subtype == "clock_rollback");
    CHECK(alerts[0].severity == Severity::Critical);
}

TEST_CASE("checkOnStartup tolerates a small backward jump within clock_rollback_tolerance_s", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    buffer.setState("last_seen_wall_clock_ms", std::to_string(amanzi::util::toEpochMs(t(100))));
    TamperMonitor monitor(defaultCfg(), nullptr, nullptr, buffer);

    auto alerts = monitor.checkOnStartup(t(98));  // 2s behind, tolerance is 5s
    CHECK(alerts.empty());
}

TEST_CASE("poll() with no GPIO inputs wired never raises cable/case alerts", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    TamperMonitor monitor(defaultCfg(), nullptr, nullptr, buffer);
    auto alerts = monitor.poll(t(0));
    CHECK_FALSE(hasSubtype(alerts, "cable_fault"));
    CHECK_FALSE(hasSubtype(alerts, "case_open"));
}

TEST_CASE("poll() raises cable_fault when the loop opens, and clears when it closes", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    auto cableInput = std::make_shared<SimulatedGpioInput>();
    TamperMonitor monitor(defaultCfg(), cableInput, nullptr, buffer);

    CHECK(monitor.poll(t(0)).empty());

    cableInput->setTriggered(true);
    auto alerts = monitor.poll(t(1));
    REQUIRE(alerts.size() == 1);
    CHECK(alerts[0].type == AlertType::Tamper);
    CHECK(alerts[0].subtype == "cable_fault");
    CHECK(alerts[0].severity == Severity::Critical);

    // Stays triggered: no repeat alert.
    CHECK(monitor.poll(t(2)).empty());

    cableInput->setTriggered(false);
    auto cleared = monitor.poll(t(3));
    REQUIRE(cleared.size() == 1);
    CHECK(cleared[0].subtype == "cable_fault_cleared");
    CHECK(cleared[0].severity == Severity::Info);
}

TEST_CASE("poll() raises case_open independently of the cable-fault input", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    auto caseInput = std::make_shared<SimulatedGpioInput>();
    TamperMonitor monitor(defaultCfg(), nullptr, caseInput, buffer);

    caseInput->setTriggered(true);
    auto alerts = monitor.poll(t(0));
    REQUIRE(alerts.size() == 1);
    CHECK(alerts[0].subtype == "case_open");
    CHECK(alerts[0].severity == Severity::Critical);
}

TEST_CASE("poll() can raise both cable_fault and case_open in the same tick", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    auto cableInput = std::make_shared<SimulatedGpioInput>();
    auto caseInput = std::make_shared<SimulatedGpioInput>();
    TamperMonitor monitor(defaultCfg(), cableInput, caseInput, buffer);

    cableInput->setTriggered(true);
    caseInput->setTriggered(true);
    auto alerts = monitor.poll(t(0));
    CHECK(hasSubtype(alerts, "cable_fault"));
    CHECK(hasSubtype(alerts, "case_open"));
}

TEST_CASE("poll() does not flag clock rollback for ordinary forward-moving timestamps", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    TamperMonitor monitor(defaultCfg(), nullptr, nullptr, buffer);

    CHECK(monitor.poll(t(0)).empty());
    CHECK_FALSE(hasSubtype(monitor.poll(t(1)), "clock_rollback"));
    CHECK_FALSE(hasSubtype(monitor.poll(t(2)), "clock_rollback"));
}

TEST_CASE("poll() flags clock rollback when wall time jumps backwards between polls", "[tamper]") {
    ReadingBuffer buffer(":memory:");
    TamperMonitor monitor(defaultCfg(), nullptr, nullptr, buffer);

    CHECK(monitor.poll(t(1000)).empty());
    auto alerts = monitor.poll(t(0));  // wall clock jumped back 1000s between polls
    REQUIRE(hasSubtype(alerts, "clock_rollback"));
}
