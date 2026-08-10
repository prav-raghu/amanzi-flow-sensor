#pragma once

#include <cstdint>

// Abstraction over "count hall-effect sensor pulses since I last asked".
// Kept intentionally tiny so both a real GPIO edge-counting backend and a
// simulated one (for dev/testing without hardware) can implement it.
namespace amanzi::sensor {

class IPulseCounter {
public:
    virtual ~IPulseCounter() = default;

    // Begins counting pulses (e.g. starts a GPIO edge-listener thread).
    virtual void start() = 0;
    virtual void stop() = 0;

    // Returns the number of pulses observed since the last call to
    // consumePulses() (or since start(), for the first call), and resets
    // the internal counter to zero. Must be safe to call from the thread
    // driving the sample loop while an implementation counts pulses on a
    // separate thread/interrupt context.
    virtual uint64_t consumePulses() = 0;
};

}  // namespace amanzi::sensor
