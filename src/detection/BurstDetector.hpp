#pragma once

#include <optional>

#include "buffer/Reading.hpp"
#include "config/Config.hpp"
#include "detection/RollingBaseline.hpp"
#include "detection/SustainedConditionTracker.hpp"

// Burst detection: flags flow that exceeds `burst_multiplier` times the
// rolling baseline for at least `min_consecutive_seconds`, uninterrupted.
// The baseline is frozen (not fed new samples) while a burst is active, so
// an ongoing burst can't drag its own baseline up and mask itself.
namespace amanzi::detection {

class BurstDetector {
public:
    explicit BurstDetector(config::BurstDetectionConfig cfg);

    std::optional<buffer::Alert> update(const buffer::Reading& r);

    double currentBaseline() const { return baseline_.value(); }
    double currentThreshold() const { return baseline_.value() * cfg_.burst_multiplier; }

private:
    config::BurstDetectionConfig cfg_;
    RollingBaseline baseline_;
    SustainedConditionTracker tracker_;
};

}  // namespace amanzi::detection
