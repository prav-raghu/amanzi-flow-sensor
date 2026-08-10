#pragma once

#include <atomic>
#include <chrono>
#include <optional>

#include "buffer/ReadingBuffer.hpp"
#include "detection/DetectionEngine.hpp"
#include "mqtt/Shipper.hpp"
#include "sensor/FlowReader.hpp"
#include "tamper/TamperMonitor.hpp"

// Orchestrates one full tick of the agent: read flow -> persist to buffer
// -> run detection -> poll tamper inputs -> attempt to ship anything
// pending. All components are injected so main.cpp can wire up either the
// real hardware/MQTT backends or the simulated ones. Every dependency is
// used through its interface (IPulseCounter/IMqttClient/IGpioInput), so
// Agent itself has no hardware- or network-specific code.
namespace amanzi::agent {

class Agent {
public:
    Agent(sensor::FlowReader flowReader, buffer::ReadingBuffer& buffer, detection::DetectionEngine detection,
          tamper::TamperMonitor tamper, mqtt::Shipper shipper, std::chrono::milliseconds sampleInterval);

    // Runs until *stopRequested becomes true, checked once per tick.
    void run(const std::atomic<bool>& stopRequested);

    // Runs exactly one tick; exposed for tests/tooling. Returns the reading
    // that was persisted.
    buffer::Reading tick();

    // Call once before the first tick: runs TamperMonitor's startup checks
    // (power-gap / clock-rollback since the last time this process ran)
    // and buffers any resulting alerts.
    void runStartupChecks();

private:
    sensor::FlowReader flowReader_;
    buffer::ReadingBuffer& buffer_;
    detection::DetectionEngine detection_;
    tamper::TamperMonitor tamper_;
    mqtt::Shipper shipper_;
    std::chrono::milliseconds sampleInterval_;

    std::chrono::steady_clock::time_point lastTickSteady_;
    bool haveLastTick_ = false;

    bool wasBrokerReachable_ = false;
    std::optional<util::SystemTimePoint> outageStartedAt_;

    void handleAlert(buffer::Alert alert);
    void handleShipResult(const mqtt::ShipResult& result, util::SystemTimePoint now);
};

}  // namespace amanzi::agent
