#include "agent/Agent.hpp"

#include <algorithm>
#include <thread>

#include "util/Logger.hpp"

namespace amanzi::agent {

Agent::Agent(sensor::FlowReader flowReader, buffer::ReadingBuffer& buffer, detection::DetectionEngine detection,
             tamper::TamperMonitor tamper, mqtt::Shipper shipper, std::chrono::milliseconds sampleInterval)
    : flowReader_(flowReader),
      buffer_(buffer),
      detection_(std::move(detection)),
      tamper_(std::move(tamper)),
      shipper_(std::move(shipper)),
      sampleInterval_(sampleInterval) {}

void Agent::runStartupChecks() {
    const auto now = std::chrono::system_clock::now();
    for (auto& alert : tamper_.checkOnStartup(now)) {
        handleAlert(std::move(alert));
    }
}

buffer::Reading Agent::tick() {
    const auto nowSteady = std::chrono::steady_clock::now();
    const auto now = std::chrono::system_clock::now();

    std::chrono::milliseconds elapsed = sampleInterval_;
    if (haveLastTick_) {
        elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(nowSteady - lastTickSteady_);
    }
    lastTickSteady_ = nowSteady;
    haveLastTick_ = true;

    buffer::Reading reading = flowReader_.sample(now, elapsed);
    reading.id = buffer_.insertReading(reading);

    for (auto& alert : detection_.update(reading)) {
        handleAlert(std::move(alert));
    }
    for (auto& alert : tamper_.poll(now)) {
        handleAlert(std::move(alert));
    }

    handleShipResult(shipper_.shipPending(), now);

    return reading;
}

void Agent::run(const std::atomic<bool>& stopRequested) {
    while (!stopRequested.load()) {
        const auto tickStart = std::chrono::steady_clock::now();
        tick();
        const auto elapsed = std::chrono::steady_clock::now() - tickStart;
        auto remaining = sampleInterval_ - std::chrono::duration_cast<std::chrono::milliseconds>(elapsed);

        // Sleep in small slices so a stop request is noticed promptly
        // instead of waiting out the full sample interval.
        const auto slice = std::chrono::milliseconds(100);
        while (remaining > std::chrono::milliseconds(0) && !stopRequested.load()) {
            const auto step = std::min(remaining, slice);
            std::this_thread::sleep_for(step);
            remaining -= step;
        }
    }
}

void Agent::handleAlert(buffer::Alert alert) {
    alert.id = buffer_.insertAlert(alert);
    const std::string line = toString(alert.type) + "/" + alert.subtype + ": " + alert.message;
    switch (alert.severity) {
        case buffer::Severity::Critical:
            util::logError(line);
            break;
        case buffer::Severity::Warning:
            util::logWarning(line);
            break;
        case buffer::Severity::Info:
            util::logInfo(line);
            break;
    }
}

void Agent::handleShipResult(const mqtt::ShipResult& result, util::SystemTimePoint now) {
    if (result.brokerReachable) {
        if (!wasBrokerReachable_) {
            buffer::Alert a;
            a.timestamp = now;
            a.type = buffer::AlertType::Connectivity;
            a.subtype = "restored";
            a.severity = buffer::Severity::Info;
            if (outageStartedAt_.has_value()) {
                const auto outageSec =
                    std::chrono::duration_cast<std::chrono::seconds>(now - *outageStartedAt_).count();
                a.value = static_cast<double>(outageSec);
                a.message = "MQTT connectivity restored after an outage of approximately " +
                            std::to_string(outageSec) + "s. Buffered readings/alerts will now ship.";
            } else {
                a.message = "MQTT connectivity established.";
            }
            handleAlert(std::move(a));
            outageStartedAt_.reset();
        }
    } else {
        if (wasBrokerReachable_) {
            buffer::Alert a;
            a.timestamp = now;
            a.type = buffer::AlertType::Connectivity;
            a.subtype = "lost";
            a.severity = buffer::Severity::Warning;
            a.message = "MQTT connectivity lost - readings and alerts will keep buffering locally until it returns.";
            handleAlert(std::move(a));
        }
        if (!outageStartedAt_.has_value()) {
            outageStartedAt_ = now;
        }
    }
    wasBrokerReachable_ = result.brokerReachable;
}

}  // namespace amanzi::agent
