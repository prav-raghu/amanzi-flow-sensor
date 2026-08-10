#pragma once

#include <string>

// Abstraction over "publish this to MQTT", so the agent's ship-on-reconnect
// logic (Shipper) is testable without a broker, and so v1 can ship with a
// libmosquitto backend while still compiling/running (buffer-only, nothing
// shipped) on a host that doesn't have libmosquitto installed.
namespace amanzi::mqtt {

class IMqttClient {
public:
    virtual ~IMqttClient() = default;

    // Attempts to (re)connect if not already connected. Non-blocking beyond
    // whatever the implementation documents; safe to call repeatedly.
    virtual bool connect() = 0;
    virtual void disconnect() = 0;
    virtual bool isConnected() const = 0;

    // Publishes one message. For qos >= 1, implementations should block
    // (bounded by a configurable timeout) until the broker acknowledges the
    // message before returning true - the caller (Shipper) only marks a
    // buffered row as shipped once publish() returns true, so returning
    // true without a real ack risks silently losing data on the next crash.
    virtual bool publish(const std::string& topic, const std::string& payload, int qos, bool retain) = 0;
};

}  // namespace amanzi::mqtt
