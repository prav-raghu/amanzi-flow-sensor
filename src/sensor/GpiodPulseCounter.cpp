#include "sensor/GpiodPulseCounter.hpp"

#include <gpiod.h>

#include <stdexcept>

#include "util/Logger.hpp"

namespace amanzi::sensor {

GpiodPulseCounter::GpiodPulseCounter(std::string chipName, unsigned int lineOffset,
                                      std::string consumerLabel)
    : chipName_(std::move(chipName)), lineOffset_(lineOffset), consumerLabel_(std::move(consumerLabel)) {}

GpiodPulseCounter::~GpiodPulseCounter() { stop(); }

void GpiodPulseCounter::start() {
    if (running_) return;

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
    if (gpiod_line_request_rising_edge_events(line_, consumerLabel_.c_str()) != 0) {
        gpiod_line_release(line_);
        line_ = nullptr;
        gpiod_chip_close(chip_);
        chip_ = nullptr;
        throw std::runtime_error("gpiod: failed to request rising-edge events on line " +
                                  std::to_string(lineOffset_));
    }

    running_ = true;
    worker_ = std::thread(&GpiodPulseCounter::runLoop, this);
}

void GpiodPulseCounter::stop() {
    if (!running_) return;
    running_ = false;
    if (worker_.joinable()) worker_.join();
    if (line_) {
        gpiod_line_release(line_);
        line_ = nullptr;
    }
    if (chip_) {
        gpiod_chip_close(chip_);
        chip_ = nullptr;
    }
}

uint64_t GpiodPulseCounter::consumePulses() { return pulses_.exchange(0); }

void GpiodPulseCounter::runLoop() {
    // Short timeout so stop() is noticed promptly rather than blocking
    // indefinitely on an interrupt that may never come (e.g. zero flow).
    const struct timespec timeout {
        0, 200000000  // 200ms
    };
    while (running_) {
        int rc = gpiod_line_event_wait(line_, &timeout);
        if (rc < 0) {
            amanzi::util::logError("gpiod: line_event_wait failed on line " +
                                    std::to_string(lineOffset_));
            break;
        }
        if (rc == 0) continue;  // timed out, loop back and re-check running_

        struct gpiod_line_event event;
        if (gpiod_line_event_read(line_, &event) != 0) {
            amanzi::util::logError("gpiod: line_event_read failed on line " +
                                    std::to_string(lineOffset_));
            continue;
        }
        pulses_.fetch_add(1, std::memory_order_relaxed);
    }
}

}  // namespace amanzi::sensor
