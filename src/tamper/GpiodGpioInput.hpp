#pragma once

#include <string>

#include "tamper/IGpioInput.hpp"

struct gpiod_chip;
struct gpiod_line;

// Real hardware backend, only built when AMANZI_ENABLE_GPIOD is set. Reads
// the level of a single digital input line via libgpiod - suitable for a
// case-open microswitch or a sensor-cable continuity loop, both of which
// are slow, static signals (unlike the flow sensor's pulse train, which
// uses GpiodPulseCounter's edge-event API instead).
//
// `triggeredWhenHigh` lets the wiring convention (active-high vs
// active-low / normally-closed loop) be configured without touching code.
namespace amanzi::tamper {

class GpiodGpioInput : public IGpioInput {
public:
    GpiodGpioInput(std::string chipName, unsigned int lineOffset, std::string consumerLabel = "amanzi-tamper",
                   bool triggeredWhenHigh = true);
    ~GpiodGpioInput() override;

    GpiodGpioInput(const GpiodGpioInput&) = delete;
    GpiodGpioInput& operator=(const GpiodGpioInput&) = delete;

    bool read() override;

private:
    std::string chipName_;
    unsigned int lineOffset_;
    std::string consumerLabel_;
    bool triggeredWhenHigh_;

    gpiod_chip* chip_ = nullptr;
    gpiod_line* line_ = nullptr;
};

}  // namespace amanzi::tamper
