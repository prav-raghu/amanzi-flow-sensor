#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "util/Clock.hpp"

// Core data types persisted to the local SQLite buffer. This is the source
// of truth: every reading and alert is written here first, and MQTT
// delivery happens afterwards, asynchronously, from what is buffered.
namespace amanzi::buffer {

using amanzi::util::SystemTimePoint;

// One flow sample, produced by the sensor read loop at `sensor.sample_interval_ms`.
struct Reading {
    int64_t id = -1;  // -1 until persisted
    SystemTimePoint timestamp;
    double flow_lpm = 0.0;
    uint64_t pulse_count = 0;
    bool shipped = false;
    std::optional<SystemTimePoint> shipped_at;
};

enum class AlertType { Leak, Burst, Tamper, Connectivity };
enum class Severity { Info, Warning, Critical };

std::string toString(AlertType type);
AlertType alertTypeFromString(const std::string& s);

std::string toString(Severity severity);
Severity severityFromString(const std::string& s);

// An event raised by the detection or tamper-monitoring logic. `subtype`
// distinguishes events within a type, e.g. type=Tamper subtype="cable_fault"
// vs subtype="power_gap". Alerts are edge-triggered: one is raised when a
// condition starts, and a paired Info-severity "*_cleared" alert is raised
// when it ends, rather than repeating every tick while the condition holds.
struct Alert {
    int64_t id = -1;
    SystemTimePoint timestamp;
    AlertType type = AlertType::Leak;
    std::string subtype;
    Severity severity = Severity::Info;
    std::string message;
    double value = 0.0;
    double threshold = 0.0;
    bool shipped = false;
    std::optional<SystemTimePoint> shipped_at;
};

}  // namespace amanzi::buffer
