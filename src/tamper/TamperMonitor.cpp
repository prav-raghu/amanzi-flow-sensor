#include "tamper/TamperMonitor.hpp"

#include <sstream>

namespace amanzi::tamper {

using amanzi::util::SystemTimePoint;

TamperMonitor::TamperMonitor(config::TamperConfig cfg, std::shared_ptr<IGpioInput> cableFaultInput,
                              std::shared_ptr<IGpioInput> caseTamperInput, buffer::ReadingBuffer& buffer)
    : cfg_(std::move(cfg)),
      cableFaultInput_(std::move(cableFaultInput)),
      caseTamperInput_(std::move(caseTamperInput)),
      buffer_(buffer) {}

namespace {
buffer::Alert makeAlert(SystemTimePoint ts, std::string subtype, buffer::Severity severity,
                         std::string message) {
    buffer::Alert a;
    a.timestamp = ts;
    a.type = buffer::AlertType::Tamper;
    a.subtype = std::move(subtype);
    a.severity = severity;
    a.message = std::move(message);
    return a;
}
}  // namespace

std::vector<buffer::Alert> TamperMonitor::checkOnStartup(SystemTimePoint now) {
    std::vector<buffer::Alert> alerts;

    auto lastSeenStr = buffer_.getState("last_seen_wall_clock_ms");
    if (lastSeenStr.has_value()) {
        const int64_t lastSeenMs = std::stoll(*lastSeenStr);
        const SystemTimePoint lastSeen = util::fromEpochMs(lastSeenMs);

        if (now >= lastSeen) {
            const auto gap = std::chrono::duration_cast<std::chrono::seconds>(now - lastSeen);
            if (gap.count() > cfg_.power_gap_threshold_s) {
                std::ostringstream msg;
                msg << "Agent restarted after an unexplained gap of " << gap.count()
                    << "s since it was last seen at " << util::toIso8601Utc(lastSeen)
                    << " (threshold " << cfg_.power_gap_threshold_s
                    << "s). Could be a power loss, a crash, or the device being powered down "
                       "deliberately - check for corroborating evidence.";
                auto alert = makeAlert(now, "power_gap", buffer::Severity::Warning, msg.str());
                alert.value = static_cast<double>(gap.count());
                alert.threshold = static_cast<double>(cfg_.power_gap_threshold_s);
                alerts.push_back(std::move(alert));
            }
        } else {
            const auto backwards = std::chrono::duration_cast<std::chrono::seconds>(lastSeen - now);
            if (backwards.count() > cfg_.clock_rollback_tolerance_s) {
                std::ostringstream msg;
                msg << "System clock is " << backwards.count()
                    << "s behind the last timestamp this agent recorded (" << util::toIso8601Utc(lastSeen)
                    << "). The clock may have been rolled back to hide activity.";
                auto alert = makeAlert(now, "clock_rollback", buffer::Severity::Critical, msg.str());
                alert.value = static_cast<double>(backwards.count());
                alert.threshold = static_cast<double>(cfg_.clock_rollback_tolerance_s);
                alerts.push_back(std::move(alert));
            }
        }
    }

    persistLastSeen(now);
    return alerts;
}

std::vector<buffer::Alert> TamperMonitor::poll(SystemTimePoint now) {
    std::vector<buffer::Alert> alerts;
    if (auto a = checkCableFault()) alerts.push_back(std::move(*a));
    if (auto a = checkCaseTamper()) alerts.push_back(std::move(*a));
    if (auto a = checkClockRollback(now)) alerts.push_back(std::move(*a));
    persistLastSeen(now);
    return alerts;
}

std::optional<buffer::Alert> TamperMonitor::checkCableFault() {
    if (!cableFaultInput_) return std::nullopt;
    const bool triggered = cableFaultInput_->read();
    if (triggered && !cableFaultActive_) {
        cableFaultActive_ = true;
        return makeAlert(std::chrono::system_clock::now(), "cable_fault", buffer::Severity::Critical,
                          "Sensor cable continuity loop opened - the flow sensor may have been "
                          "disconnected or its cable cut.");
    }
    if (!triggered && cableFaultActive_) {
        cableFaultActive_ = false;
        return makeAlert(std::chrono::system_clock::now(), "cable_fault_cleared", buffer::Severity::Info,
                          "Sensor cable continuity loop restored.");
    }
    return std::nullopt;
}

std::optional<buffer::Alert> TamperMonitor::checkCaseTamper() {
    if (!caseTamperInput_) return std::nullopt;
    const bool triggered = caseTamperInput_->read();
    if (triggered && !caseTamperActive_) {
        caseTamperActive_ = true;
        return makeAlert(std::chrono::system_clock::now(), "case_open", buffer::Severity::Critical,
                          "Enclosure tamper switch triggered - the device housing may have been opened.");
    }
    if (!triggered && caseTamperActive_) {
        caseTamperActive_ = false;
        return makeAlert(std::chrono::system_clock::now(), "case_open_cleared", buffer::Severity::Info,
                          "Enclosure tamper switch reset.");
    }
    return std::nullopt;
}

std::optional<buffer::Alert> TamperMonitor::checkClockRollback(SystemTimePoint now) {
    if (!haveLast_) return std::nullopt;

    const auto steadyNow = std::chrono::steady_clock::now();
    const auto monotonicDelta = std::chrono::duration_cast<std::chrono::milliseconds>(steadyNow - lastMonotonic_);
    const auto wallDelta = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastWall_);
    const auto tolerance = std::chrono::milliseconds(cfg_.clock_rollback_tolerance_s * 1000);

    if ((monotonicDelta - wallDelta) > tolerance) {
        const auto missingSeconds =
            std::chrono::duration_cast<std::chrono::seconds>(monotonicDelta - wallDelta).count();
        std::ostringstream msg;
        msg << "Wall clock advanced " << missingSeconds
            << "s less than real elapsed time since the last check - the system clock may have "
               "been moved backwards while the agent was running.";
        auto alert = makeAlert(now, "clock_rollback", buffer::Severity::Critical, msg.str());
        alert.value = static_cast<double>(missingSeconds);
        alert.threshold = static_cast<double>(cfg_.clock_rollback_tolerance_s);
        return alert;
    }
    return std::nullopt;
}

void TamperMonitor::persistLastSeen(SystemTimePoint now) {
    buffer_.setState("last_seen_wall_clock_ms", std::to_string(util::toEpochMs(now)));
    lastMonotonic_ = std::chrono::steady_clock::now();
    lastWall_ = now;
    haveLast_ = true;
}

}  // namespace amanzi::tamper
