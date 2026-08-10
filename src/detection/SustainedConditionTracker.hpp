#pragma once

#include <chrono>
#include <optional>

#include "util/Clock.hpp"

// Shared "has this boolean condition held continuously for at least N
// seconds" state machine, used by both the leak and burst detectors (and
// reusable by tamper heuristics). It is edge-triggered: update() reports
// only the sample where the sustained state starts or clears, not every
// sample while it holds - callers use that to raise exactly one alert per
// episode instead of spamming one per reading.
namespace amanzi::detection {

enum class Edge { None, BecameActive, BecameInactive };

class SustainedConditionTracker {
public:
    explicit SustainedConditionTracker(std::chrono::seconds minSustained) : minSustained_(minSustained) {}

    // Feed the next sample in chronological order. Any gap in the condition
    // (conditionMet == false) resets the sustained-duration timer - the
    // condition must hold uninterrupted for minSustained to fire.
    Edge update(bool conditionMet, util::SystemTimePoint ts) {
        if (!conditionMet) {
            conditionSince_.reset();
            if (active_) {
                active_ = false;
                return Edge::BecameInactive;
            }
            return Edge::None;
        }

        if (!conditionSince_.has_value()) {
            conditionSince_ = ts;
        }
        if (!active_ && (ts - *conditionSince_) >= minSustained_) {
            active_ = true;
            return Edge::BecameActive;
        }
        return Edge::None;
    }

    bool active() const { return active_; }

    void reset() {
        conditionSince_.reset();
        active_ = false;
    }

private:
    std::chrono::seconds minSustained_;
    std::optional<util::SystemTimePoint> conditionSince_;
    bool active_ = false;
};

}  // namespace amanzi::detection
