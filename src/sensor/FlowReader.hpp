#pragma once

#include <chrono>

#include "buffer/Reading.hpp"
#include "sensor/IPulseCounter.hpp"
#include "util/Clock.hpp"

// Converts raw pulse counts into a calibrated flow reading (L/min), using
// the sensor's pulses-per-liter constant. This is the only place that
// touches raw pulses; everything downstream (buffer, detection, tamper,
// MQTT) works with Reading values.
namespace amanzi::sensor {

class FlowReader {
public:
    FlowReader(IPulseCounter& counter, double pulsesPerLiter) : counter_(counter), pulsesPerLiter_(pulsesPerLiter) {}

    // Call once per sample tick with the actual wall-clock time elapsed
    // since the previous call, so the L/min figure stays accurate even if
    // the loop jitters or a tick is skipped (e.g. after catching up from a
    // stall).
    buffer::Reading sample(util::SystemTimePoint now, std::chrono::milliseconds elapsed) {
        const uint64_t pulses = counter_.consumePulses();
        buffer::Reading r;
        r.timestamp = now;
        r.pulse_count = pulses;
        if (elapsed.count() > 0) {
            const double liters = static_cast<double>(pulses) / pulsesPerLiter_;
            r.flow_lpm = liters * (60000.0 / static_cast<double>(elapsed.count()));
        } else {
            r.flow_lpm = 0.0;
        }
        return r;
    }

private:
    IPulseCounter& counter_;
    double pulsesPerLiter_;
};

}  // namespace amanzi::sensor
