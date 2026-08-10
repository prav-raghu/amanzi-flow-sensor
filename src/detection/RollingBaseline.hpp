#pragma once

#include <chrono>
#include <deque>

#include "buffer/Reading.hpp"
#include "util/Clock.hpp"

// Maintains a rolling "normal" flow baseline over a trailing time window.
// The baseline is the average of *active* samples (flow above
// minBaselineLpm) in the window, falling back to minBaselineLpm itself when
// there is no recent active flow - otherwise a baseline near zero would
// turn burst_multiplier * baseline into ~0, flagging any trickle as a
// burst. Callers (BurstDetector) should stop feeding readings into this
// while a burst is actively in progress, so the baseline reflects the
// pre-burst normal rather than being dragged up by the burst itself.
namespace amanzi::detection {

class RollingBaseline {
public:
    RollingBaseline(std::chrono::seconds window, double minBaselineLpm)
        : window_(window), minBaselineLpm_(minBaselineLpm) {}

    void addReading(const buffer::Reading& r) {
        samples_.push_back(r);
        trim(r.timestamp);
    }

    // Current baseline in L/min, always >= minBaselineLpm.
    double value() const {
        if (samples_.empty()) return minBaselineLpm_;
        double sum = 0.0;
        size_t count = 0;
        for (const auto& s : samples_) {
            if (s.flow_lpm > minBaselineLpm_) {
                sum += s.flow_lpm;
                ++count;
            }
        }
        if (count == 0) return minBaselineLpm_;
        return sum / static_cast<double>(count);
    }

    void reset() { samples_.clear(); }

private:
    void trim(util::SystemTimePoint now) {
        while (!samples_.empty() && (now - samples_.front().timestamp) > window_) {
            samples_.pop_front();
        }
    }

    std::chrono::seconds window_;
    double minBaselineLpm_;
    std::deque<buffer::Reading> samples_;
};

}  // namespace amanzi::detection
