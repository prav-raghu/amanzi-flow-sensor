#pragma once

#include <cstddef>
#include <string>

#include "buffer/ReadingBuffer.hpp"
#include "mqtt/IMqttClient.hpp"

// "Ship on reconnect": drains buffered readings and alerts to MQTT, oldest
// first, once the broker is reachable. A row is marked shipped (never
// deleted - the local buffer keeps full history) only after publish()
// confirms delivery. If a publish fails partway through a batch, shipping
// stops immediately rather than skipping ahead, so ordering is preserved
// and nothing is marked shipped without being sent.
namespace amanzi::mqtt {

struct ShipResult {
    size_t readingsShipped = 0;
    size_t alertsShipped = 0;
    bool brokerReachable = false;
};

class Shipper {
public:
    Shipper(buffer::ReadingBuffer& buffer, IMqttClient& mqtt, std::string deviceId, int batchSize, int qos);

    // Safe to call on every agent tick: returns quickly if the broker is
    // unreachable or there is nothing pending.
    ShipResult shipPending();

private:
    buffer::ReadingBuffer& buffer_;
    IMqttClient& mqtt_;
    std::string deviceId_;
    int batchSize_;
    int qos_;
};

}  // namespace amanzi::mqtt
