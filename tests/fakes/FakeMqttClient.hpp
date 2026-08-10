#pragma once

#include <string>
#include <vector>

#include "mqtt/IMqttClient.hpp"

// Test double for IMqttClient: lets tests control connectivity and publish
// success/failure deterministically, and records what was published (and
// in what order) for assertions.
namespace amanzi::test {

struct PublishedMessage {
    std::string topic;
    std::string payload;
    int qos;
    bool retain;
};

class FakeMqttClient : public mqtt::IMqttClient {
public:
    bool connect() override {
        connectCalls++;
        if (allowConnect) connected_ = true;
        return connected_;
    }
    void disconnect() override { connected_ = false; }
    bool isConnected() const override { return connected_; }

    bool publish(const std::string& topic, const std::string& payload, int qos, bool retain) override {
        if (!connected_) return false;
        ++publishCallCount;
        if (failOnPublishNumber != 0 && publishCallCount == failOnPublishNumber) {
            return false;
        }
        published.push_back({topic, payload, qos, retain});
        return true;
    }

    // Test controls.
    bool allowConnect = true;
    int connectCalls = 0;
    // 1-indexed: fails exactly the Nth publish() call made while connected
    // (calls made while disconnected fail without counting). 0 means never
    // fail.
    int failOnPublishNumber = 0;
    int publishCallCount = 0;

    // Test observations.
    std::vector<PublishedMessage> published;

private:
    bool connected_ = false;
};

}  // namespace amanzi::test
