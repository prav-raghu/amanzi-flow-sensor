#pragma once

#include <atomic>
#include <cstdint>

#include "sensor/IPulseCounter.hpp"

// Test/dev backend: pulses are injected programmatically (injectPulses) or
// via a synthetic flow generator, instead of coming from real hardware.
// Thread-safe: injectPulses() and consumePulses() may be called concurrently.
namespace amanzi::sensor {

class SimulatedPulseCounter : public IPulseCounter {
public:
    void start() override { running_ = true; }
    void stop() override { running_ = false; }
    uint64_t consumePulses() override { return running_ ? pulses_.exchange(0) : 0; }

    void injectPulses(uint64_t count) {
        if (running_) pulses_.fetch_add(count);
    }

private:
    std::atomic<uint64_t> pulses_{0};
    std::atomic<bool> running_{false};
};

}  // namespace amanzi::sensor
