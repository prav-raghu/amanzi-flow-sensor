#pragma once

#include "mqtt/IMqttClient.hpp"

// Used when MQTT is disabled in config, or when the real backend was not
// compiled in (no libmosquitto at build time). Always reports "not
// connected" and never ships anything - the agent still buffers every
// reading/alert locally, it just never drains the queue. This makes
// "MQTT off" a supported, safe mode rather than a build failure.
namespace amanzi::mqtt {

class NullMqttClient : public IMqttClient {
public:
    bool connect() override { return false; }
    void disconnect() override {}
    bool isConnected() const override { return false; }
    bool publish(const std::string&, const std::string&, int, bool) override { return false; }
};

}  // namespace amanzi::mqtt
