#pragma once

#include <string>

#include "buffer/Reading.hpp"

// MQTT topic naming and JSON payload encoding. Kept dependency-free (no
// JSON library): payloads have a small, fixed shape, so they're built with
// a minimal hand-rolled escaper rather than pulling in a parser/serializer
// we only ever use in one direction.
namespace amanzi::mqtt {

std::string readingTopic(const std::string& deviceId);  // telemetry/water/{device_id}/reading
std::string alertTopic(const std::string& deviceId);     // telemetry/water/{device_id}/alert

std::string readingPayload(const buffer::Reading& r, const std::string& deviceId);
std::string alertPayload(const buffer::Alert& a, const std::string& deviceId);

}  // namespace amanzi::mqtt
