#pragma once

// A single digital tamper input (case-open switch, sensor cable-continuity
// loop, ...). read() returns true when the input is in its "triggered"
// state - wiring convention (active-high vs active-low, normally-closed
// loop) is the concrete implementation's concern, not the caller's.
namespace amanzi::tamper {

class IGpioInput {
public:
    virtual ~IGpioInput() = default;
    virtual bool read() = 0;
};

}  // namespace amanzi::tamper
