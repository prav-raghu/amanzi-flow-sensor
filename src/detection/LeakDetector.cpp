#include "detection/LeakDetector.hpp"

#include <sstream>

namespace amanzi::detection {

LeakDetector::LeakDetector(config::LeakDetectionConfig cfg)
    : cfg_(std::move(cfg)),
      tracker_(std::chrono::seconds(cfg_.min_sustained_seconds)),
      quietStartMinute_(util::parseHhMmToMinuteOfDay(cfg_.quiet_window_start)),
      quietEndMinute_(util::parseHhMmToMinuteOfDay(cfg_.quiet_window_end)) {}

bool LeakDetector::inQuietWindow(util::SystemTimePoint ts) const {
    return util::minuteOfDayInWindow(util::localMinuteOfDay(ts), quietStartMinute_, quietEndMinute_);
}

std::optional<buffer::Alert> LeakDetector::update(const buffer::Reading& r) {
    const bool conditionMet = inQuietWindow(r.timestamp) && r.flow_lpm > cfg_.min_flow_lpm;
    const Edge edge = tracker_.update(conditionMet, r.timestamp);

    if (edge == Edge::None) return std::nullopt;

    buffer::Alert alert;
    alert.timestamp = r.timestamp;
    alert.type = buffer::AlertType::Leak;
    alert.value = r.flow_lpm;
    alert.threshold = cfg_.min_flow_lpm;

    if (edge == Edge::BecameActive) {
        alert.subtype = "sustained_quiet_window_flow";
        alert.severity = buffer::Severity::Warning;
        std::ostringstream msg;
        msg << "Non-zero flow (" << r.flow_lpm << " L/min) sustained for at least "
            << cfg_.min_sustained_seconds << "s during quiet window " << cfg_.quiet_window_start << "-"
            << cfg_.quiet_window_end << " - possible slow leak.";
        alert.message = msg.str();
    } else {
        alert.subtype = "sustained_quiet_window_flow_cleared";
        alert.severity = buffer::Severity::Info;
        alert.message = "Quiet-window flow returned to normal.";
    }
    return alert;
}

}  // namespace amanzi::detection
