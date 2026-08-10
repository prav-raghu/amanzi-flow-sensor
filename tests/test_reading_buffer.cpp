#include <catch2/catch_test_macros.hpp>

#include "buffer/ReadingBuffer.hpp"

using namespace amanzi::buffer;
using amanzi::util::SystemTimePoint;

namespace {
SystemTimePoint t(int seconds) { return SystemTimePoint(std::chrono::seconds(seconds)); }

Reading makeReading(int seconds, double lpm, uint64_t pulses) {
    Reading r;
    r.timestamp = t(seconds);
    r.flow_lpm = lpm;
    r.pulse_count = pulses;
    return r;
}

Alert makeAlert(int seconds, AlertType type, const std::string& subtype) {
    Alert a;
    a.timestamp = t(seconds);
    a.type = type;
    a.subtype = subtype;
    a.severity = Severity::Warning;
    a.message = "test alert";
    a.value = 1.0;
    a.threshold = 2.0;
    return a;
}
}  // namespace

TEST_CASE("inserted readings round-trip with an assigned id and shipped=false", "[buffer]") {
    ReadingBuffer buffer(":memory:");
    const int64_t id = buffer.insertReading(makeReading(100, 3.5, 42));
    CHECK(id > 0);

    auto last = buffer.lastReading();
    REQUIRE(last.has_value());
    CHECK(last->id == id);
    CHECK(last->flow_lpm == 3.5);
    CHECK(last->pulse_count == 42);
    CHECK(last->shipped == false);
    CHECK_FALSE(last->shipped_at.has_value());
}

TEST_CASE("unshipped readings are returned oldest-first", "[buffer]") {
    ReadingBuffer buffer(":memory:");
    buffer.insertReading(makeReading(300, 1.0, 1));
    buffer.insertReading(makeReading(100, 1.0, 1));
    buffer.insertReading(makeReading(200, 1.0, 1));

    auto pending = buffer.fetchUnshippedReadings(10);
    REQUIRE(pending.size() == 3);
    CHECK(pending[0].timestamp == t(100));
    CHECK(pending[1].timestamp == t(200));
    CHECK(pending[2].timestamp == t(300));
}

TEST_CASE("fetchUnshippedReadings respects the limit", "[buffer]") {
    ReadingBuffer buffer(":memory:");
    for (int i = 0; i < 5; ++i) buffer.insertReading(makeReading(i, 1.0, 1));
    CHECK(buffer.fetchUnshippedReadings(2).size() == 2);
    CHECK(buffer.unshippedReadingCount() == 5);
}

TEST_CASE("marking a reading shipped removes it from the unshipped set but keeps the row", "[buffer]") {
    ReadingBuffer buffer(":memory:");
    const int64_t id = buffer.insertReading(makeReading(0, 1.0, 1));
    REQUIRE(buffer.unshippedReadingCount() == 1);

    buffer.markReadingShipped(id, t(10));
    CHECK(buffer.unshippedReadingCount() == 0);
    CHECK(buffer.fetchUnshippedReadings(10).empty());

    // The row itself still exists - shipped rows are marked, never deleted.
    auto last = buffer.lastReading();
    REQUIRE(last.has_value());
    CHECK(last->id == id);
    CHECK(last->shipped == true);
    REQUIRE(last->shipped_at.has_value());
    CHECK(*last->shipped_at == t(10));
}

TEST_CASE("alerts round-trip all fields including type/severity", "[buffer]") {
    ReadingBuffer buffer(":memory:");
    const int64_t id = buffer.insertAlert(makeAlert(50, AlertType::Burst, "flow_spike"));
    auto pending = buffer.fetchUnshippedAlerts(10);
    REQUIRE(pending.size() == 1);
    CHECK(pending[0].id == id);
    CHECK(pending[0].type == AlertType::Burst);
    CHECK(pending[0].subtype == "flow_spike");
    CHECK(pending[0].severity == Severity::Warning);
    CHECK(pending[0].message == "test alert");
    CHECK(pending[0].value == 1.0);
    CHECK(pending[0].threshold == 2.0);
}

TEST_CASE("marking an alert shipped removes it from the unshipped set but keeps the row", "[buffer]") {
    ReadingBuffer buffer(":memory:");
    const int64_t id = buffer.insertAlert(makeAlert(0, AlertType::Leak, "sustained_quiet_window_flow"));
    buffer.markAlertShipped(id, t(5));
    CHECK(buffer.unshippedAlertCount() == 0);
    CHECK(buffer.fetchUnshippedAlerts(10).empty());
}

TEST_CASE("fetchReadingsSince returns rows within [since, until)", "[buffer]") {
    ReadingBuffer buffer(":memory:");
    buffer.insertReading(makeReading(0, 1.0, 1));
    buffer.insertReading(makeReading(50, 1.0, 1));
    buffer.insertReading(makeReading(100, 1.0, 1));
    buffer.insertReading(makeReading(150, 1.0, 1));

    auto rows = buffer.fetchReadingsSince(t(50), t(150));
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].timestamp == t(50));
    CHECK(rows[1].timestamp == t(100));
}

TEST_CASE("agent_state key/value store persists and upserts", "[buffer]") {
    ReadingBuffer buffer(":memory:");
    CHECK_FALSE(buffer.getState("last_seen_wall_clock_ms").has_value());

    buffer.setState("last_seen_wall_clock_ms", "1000");
    auto v = buffer.getState("last_seen_wall_clock_ms");
    REQUIRE(v.has_value());
    CHECK(*v == "1000");

    buffer.setState("last_seen_wall_clock_ms", "2000");
    v = buffer.getState("last_seen_wall_clock_ms");
    REQUIRE(v.has_value());
    CHECK(*v == "2000");
}
