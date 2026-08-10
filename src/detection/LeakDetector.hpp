#pragma once

#include <optional>

#include "buffer/Reading.hpp"
#include "config/Config.hpp"
#include "detection/SustainedConditionTracker.hpp"

// Slow-leak detection: flags sustained non-zero flow during a configurable
// quiet window (e.g. 2-4am), when nothing in the house should be drawing
// water. Consumes readings from the buffer in chronological order (see
// DetectionEngine); does not look at raw pulses.
namespace amanzi::detection {

class LeakDetector {
public:
    explicit LeakDetector(config::LeakDetectionConfig cfg);

    // Returns an alert if this reading causes the leak condition to start
    // or clear; std::nullopt otherwise.
    std::optional<buffer::Alert> update(const buffer::Reading& r);

private:
    config::LeakDetectionConfig cfg_;
    SustainedConditionTracker tracker_;
    int quietStartMinute_;
    int quietEndMinute_;

    bool inQuietWindow(util::SystemTimePoint ts) const;
};

}  // namespace amanzi::detection
