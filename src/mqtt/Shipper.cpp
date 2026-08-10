#include "mqtt/Shipper.hpp"

#include "mqtt/Topics.hpp"

namespace amanzi::mqtt {

Shipper::Shipper(buffer::ReadingBuffer& buffer, IMqttClient& mqtt, std::string deviceId, int batchSize,
                  int qos)
    : buffer_(buffer), mqtt_(mqtt), deviceId_(std::move(deviceId)), batchSize_(batchSize), qos_(qos) {}

ShipResult Shipper::shipPending() {
    ShipResult result;

    if (!mqtt_.isConnected()) {
        if (!mqtt_.connect()) {
            result.brokerReachable = false;
            return result;
        }
    }
    result.brokerReachable = true;

    const auto readings = buffer_.fetchUnshippedReadings(batchSize_);
    for (const auto& r : readings) {
        const std::string topic = readingTopic(deviceId_);
        const std::string payload = readingPayload(r, deviceId_);
        if (!mqtt_.publish(topic, payload, qos_, false)) {
            // Preserve order: stop here rather than skipping this row and
            // shipping a later one out of sequence.
            return result;
        }
        buffer_.markReadingShipped(r.id, std::chrono::system_clock::now());
        ++result.readingsShipped;
    }

    const auto alerts = buffer_.fetchUnshippedAlerts(batchSize_);
    for (const auto& a : alerts) {
        const std::string topic = alertTopic(deviceId_);
        const std::string payload = alertPayload(a, deviceId_);
        if (!mqtt_.publish(topic, payload, qos_, false)) {
            return result;
        }
        buffer_.markAlertShipped(a.id, std::chrono::system_clock::now());
        ++result.alertsShipped;
    }

    return result;
}

}  // namespace amanzi::mqtt
