#pragma once

#include <atomic>

#include "tamper/IGpioInput.hpp"

// Test/dev backend: triggered state is set programmatically instead of
// being read from real hardware.
namespace amanzi::tamper {

class SimulatedGpioInput : public IGpioInput {
public:
    bool read() override { return triggered_; }
    void setTriggered(bool triggered) { triggered_ = triggered; }

private:
    std::atomic<bool> triggered_{false};
};

}  // namespace amanzi::tamper
