#include "detection/BurstDetector.hpp"

#include <sstream>

namespace amanzi::detection {

BurstDetector::BurstDetector(config::BurstDetectionConfig cfg)
    : cfg_(std::move(cfg)),
      baseline_(std::chrono::minutes(cfg_.baseline_window_minutes), cfg_.min_baseline_lpm),
      tracker_(std::chrono::seconds(cfg_.min_consecutive_seconds)) {}

std::optional<buffer::Alert> BurstDetector::update(const buffer::Reading& r) {
    const double threshold = currentThreshold();
    const bool conditionMet = r.flow_lpm > threshold;
    const Edge edge = tracker_.update(conditionMet, r.timestamp);

    // Only let flow at-or-below the current threshold shape the baseline -
    // freeze it as soon as a reading is elevated, rather than waiting for
    // min_consecutive_seconds to confirm a burst, so a ramping spike can't
    // gradually drag its own baseline (and therefore threshold) upward.
    if (!conditionMet) {
        baseline_.addReading(r);
    }

    if (edge == Edge::None) return std::nullopt;

    buffer::Alert alert;
    alert.timestamp = r.timestamp;
    alert.type = buffer::AlertType::Burst;
    alert.value = r.flow_lpm;
    alert.threshold = threshold;

    if (edge == Edge::BecameActive) {
        alert.subtype = "flow_spike";
        alert.severity = buffer::Severity::Critical;
        std::ostringstream msg;
        msg << "Flow rate " << r.flow_lpm << " L/min exceeded " << cfg_.burst_multiplier
            << "x baseline (baseline=" << currentBaseline() << " L/min, threshold=" << threshold
            << " L/min) for at least " << cfg_.min_consecutive_seconds << "s - possible burst pipe.";
        alert.message = msg.str();
    } else {
        alert.subtype = "flow_spike_cleared";
        alert.severity = buffer::Severity::Info;
        alert.message = "Flow rate returned below burst threshold.";
    }
    return alert;
}

}  // namespace amanzi::detection
