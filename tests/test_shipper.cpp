#include <catch2/catch_test_macros.hpp>

#include "buffer/ReadingBuffer.hpp"
#include "fakes/FakeMqttClient.hpp"
#include "mqtt/Shipper.hpp"
#include "mqtt/Topics.hpp"

using namespace amanzi::mqtt;
using namespace amanzi::buffer;
using amanzi::test::FakeMqttClient;

namespace {
amanzi::util::SystemTimePoint t(int seconds) {
    return amanzi::util::SystemTimePoint(std::chrono::seconds(seconds));
}

Reading makeReading(int seconds, double lpm) {
    Reading r;
    r.timestamp = t(seconds);
    r.flow_lpm = lpm;
    r.pulse_count = 1;
    return r;
}

Alert makeAlert(int seconds) {
    Alert a;
    a.timestamp = t(seconds);
    a.type = AlertType::Burst;
    a.subtype = "flow_spike";
    a.severity = Severity::Critical;
    a.message = "test";
    return a;
}
}  // namespace

TEST_CASE("shipPending leaves everything buffered when the broker is unreachable", "[shipper]") {
    ReadingBuffer buffer(":memory:");
    buffer.insertReading(makeReading(0, 1.0));
    FakeMqttClient mqtt;
    mqtt.allowConnect = false;
    Shipper shipper(buffer, mqtt, "dev1", 50, 1);

    auto result = shipper.shipPending();
    CHECK_FALSE(result.brokerReachable);
    CHECK(result.readingsShipped == 0);
    CHECK(buffer.unshippedReadingCount() == 1);
    CHECK(mqtt.published.empty());
}

TEST_CASE("shipPending connects, ships readings and alerts in order, and marks them shipped", "[shipper]") {
    ReadingBuffer buffer(":memory:");
    buffer.insertReading(makeReading(20, 1.0));
    buffer.insertReading(makeReading(10, 2.0));
    buffer.insertAlert(makeAlert(5));

    FakeMqttClient mqtt;
    Shipper shipper(buffer, mqtt, "dev1", 50, 1);

    auto result = shipper.shipPending();
    CHECK(result.brokerReachable);
    CHECK(result.readingsShipped == 2);
    CHECK(result.alertsShipped == 1);
    CHECK(buffer.unshippedReadingCount() == 0);
    CHECK(buffer.unshippedAlertCount() == 0);

    REQUIRE(mqtt.published.size() == 3);
    // Readings ship oldest-first ...
    CHECK(mqtt.published[0].topic == readingTopic("dev1"));
    CHECK(mqtt.published[0].payload.find("\"flow_lpm\":2.0000") != std::string::npos);
    CHECK(mqtt.published[1].topic == readingTopic("dev1"));
    CHECK(mqtt.published[1].payload.find("\"flow_lpm\":1.0000") != std::string::npos);
    // ... then the alert.
    CHECK(mqtt.published[2].topic == alertTopic("dev1"));
    for (const auto& m : mqtt.published) {
        CHECK(m.qos == 1);
        CHECK(m.retain == false);
    }
}

TEST_CASE("shipped rows are marked, not deleted", "[shipper]") {
    ReadingBuffer buffer(":memory:");
    const int64_t id = buffer.insertReading(makeReading(0, 1.0));
    FakeMqttClient mqtt;
    Shipper shipper(buffer, mqtt, "dev1", 50, 1);
    shipper.shipPending();

    auto last = buffer.lastReading();
    REQUIRE(last.has_value());
    CHECK(last->id == id);
    CHECK(last->shipped == true);
}

TEST_CASE("a publish failure stops shipping at that row, preserving order", "[shipper]") {
    ReadingBuffer buffer(":memory:");
    buffer.insertReading(makeReading(0, 1.0));
    buffer.insertReading(makeReading(1, 2.0));
    buffer.insertReading(makeReading(2, 3.0));

    FakeMqttClient mqtt;
    mqtt.failOnPublishNumber = 2;  // the 2nd reading's publish fails
    Shipper shipper(buffer, mqtt, "dev1", 50, 1);

    auto result = shipper.shipPending();
    CHECK(result.readingsShipped == 1);
    CHECK(buffer.unshippedReadingCount() == 2);

    // Retrying later (once the transient failure clears) resumes in order.
    auto result2 = shipper.shipPending();
    CHECK(result2.readingsShipped == 2);
    CHECK(buffer.unshippedReadingCount() == 0);
}

TEST_CASE("shipPending respects batchSize, draining a large backlog over multiple calls", "[shipper]") {
    ReadingBuffer buffer(":memory:");
    for (int i = 0; i < 5; ++i) buffer.insertReading(makeReading(i, 1.0));

    FakeMqttClient mqtt;
    Shipper shipper(buffer, mqtt, "dev1", 2, 1);

    CHECK(shipper.shipPending().readingsShipped == 2);
    CHECK(shipper.shipPending().readingsShipped == 2);
    CHECK(shipper.shipPending().readingsShipped == 1);
    CHECK(buffer.unshippedReadingCount() == 0);
}

TEST_CASE("shipPending does not reconnect when already connected", "[shipper]") {
    ReadingBuffer buffer(":memory:");
    FakeMqttClient mqtt;
    mqtt.connect();
    mqtt.connectCalls = 0;  // reset after the setup call above

    Shipper shipper(buffer, mqtt, "dev1", 50, 1);
    shipper.shipPending();
    CHECK(mqtt.connectCalls == 0);
}
