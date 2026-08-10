#include "mqtt/Topics.hpp"

#include <cstdio>
#include <sstream>

#include "util/Clock.hpp"

namespace amanzi::mqtt {
namespace {

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out;
}

std::string jsonNumber(double v) {
    // Fixed precision is fine for flow rates / thresholds; avoids
    // scientific notation and keeps payloads stable/diffable.
    std::ostringstream oss;
    oss.precision(4);
    oss << std::fixed << v;
    return oss.str();
}

}  // namespace

std::string readingTopic(const std::string& deviceId) { return "telemetry/water/" + deviceId + "/reading"; }
std::string alertTopic(const std::string& deviceId) { return "telemetry/water/" + deviceId + "/alert"; }

std::string readingPayload(const buffer::Reading& r, const std::string& deviceId) {
    std::ostringstream oss;
    oss << "{"
        << "\"device_id\":\"" << jsonEscape(deviceId) << "\","
        << "\"reading_id\":" << r.id << ","
        << "\"ts\":\"" << util::toIso8601Utc(r.timestamp) << "\","
        << "\"flow_lpm\":" << jsonNumber(r.flow_lpm) << ","
        << "\"pulse_count\":" << r.pulse_count << "}";
    return oss.str();
}

std::string alertPayload(const buffer::Alert& a, const std::string& deviceId) {
    std::ostringstream oss;
    oss << "{"
        << "\"device_id\":\"" << jsonEscape(deviceId) << "\","
        << "\"alert_id\":" << a.id << ","
        << "\"ts\":\"" << util::toIso8601Utc(a.timestamp) << "\","
        << "\"type\":\"" << toString(a.type) << "\","
        << "\"subtype\":\"" << jsonEscape(a.subtype) << "\","
        << "\"severity\":\"" << toString(a.severity) << "\","
        << "\"message\":\"" << jsonEscape(a.message) << "\","
        << "\"value\":" << jsonNumber(a.value) << ","
        << "\"threshold\":" << jsonNumber(a.threshold) << "}";
    return oss.str();
}

}  // namespace amanzi::mqtt
