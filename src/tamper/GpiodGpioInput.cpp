#include "tamper/GpiodGpioInput.hpp"

#include <gpiod.h>

#include <stdexcept>

namespace amanzi::tamper {

GpiodGpioInput::GpiodGpioInput(std::string chipName, unsigned int lineOffset, std::string consumerLabel,
                                bool triggeredWhenHigh)
    : chipName_(std::move(chipName)),
      lineOffset_(lineOffset),
      consumerLabel_(std::move(consumerLabel)),
      triggeredWhenHigh_(triggeredWhenHigh) {
    chip_ = gpiod_chip_open_by_name(chipName_.c_str());
    if (!chip_) {
        throw std::runtime_error("gpiod: failed to open chip '" + chipName_ + "'");
    }
    line_ = gpiod_chip_get_line(chip_, lineOffset_);
    if (!line_) {
        gpiod_chip_close(chip_);
        chip_ = nullptr;
        throw std::runtime_error("gpiod: failed to get line " + std::to_string(lineOffset_) +
                                  " on chip '" + chipName_ + "'");
    }
    if (gpiod_line_request_input(line_, consumerLabel_.c_str()) != 0) {
        gpiod_line_release(line_);
        line_ = nullptr;
        gpiod_chip_close(chip_);
        chip_ = nullptr;
        throw std::runtime_error("gpiod: failed to request input mode on line " +
                                  std::to_string(lineOffset_));
    }
}

GpiodGpioInput::~GpiodGpioInput() {
    if (line_) gpiod_line_release(line_);
    if (chip_) gpiod_chip_close(chip_);
}

bool GpiodGpioInput::read() {
    const int value = gpiod_line_get_value(line_);
    if (value < 0) {
        throw std::runtime_error("gpiod: failed to read line " + std::to_string(lineOffset_));
    }
    const bool high = value != 0;
    return triggeredWhenHigh_ ? high : !high;
}

}  // namespace amanzi::tamper
