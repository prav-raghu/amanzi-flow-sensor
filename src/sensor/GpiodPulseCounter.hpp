#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>

#include "sensor/IPulseCounter.hpp"

struct gpiod_chip;
struct gpiod_line;

// Real hardware backend, only built when AMANZI_ENABLE_GPIOD is set
// (libgpiod-dev found at configure time). Counts rising edges on a GPIO
// line via libgpiod's event API on a dedicated background thread.
//
// Verify `gpio_chip`/`gpio_pin` against your actual wiring before deploying
// - line numbering differs between SBCs (Raspberry Pi header pin numbers
// are NOT the same as BCM/gpiochip line offsets).
namespace amanzi::sensor {

class GpiodPulseCounter : public IPulseCounter {
public:
    GpiodPulseCounter(std::string chipName, unsigned int lineOffset,
                       std::string consumerLabel = "amanzi-flow-sensor");
    ~GpiodPulseCounter() override;

    GpiodPulseCounter(const GpiodPulseCounter&) = delete;
    GpiodPulseCounter& operator=(const GpiodPulseCounter&) = delete;

    void start() override;
    void stop() override;
    uint64_t consumePulses() override;

private:
    void runLoop();

    std::string chipName_;
    unsigned int lineOffset_;
    std::string consumerLabel_;

    gpiod_chip* chip_ = nullptr;
    gpiod_line* line_ = nullptr;
    std::atomic<uint64_t> pulses_{0};
    std::atomic<bool> running_{false};
    std::thread worker_;
};

}  // namespace amanzi::sensor
