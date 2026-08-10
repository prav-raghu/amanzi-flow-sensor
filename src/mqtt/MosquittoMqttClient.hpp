#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>

#include "config/Config.hpp"
#include "mqtt/IMqttClient.hpp"

struct mosquitto;

// Real MQTT backend, only built when AMANZI_ENABLE_MOSQUITTO is set
// (libmosquitto found at configure time). Runs libmosquitto's own
// background network thread (mosquitto_loop_start); isConnected() reflects
// the broker's actual CONNACK/disconnect via callbacks, not just whether a
// connect attempt was dispatched. For qos >= 1, publish() blocks (bounded
// by mqtt.publish_timeout_ms) until the broker's PUBACK/PUBCOMP arrives.
namespace amanzi::mqtt {

class MosquittoMqttClient : public IMqttClient {
public:
    explicit MosquittoMqttClient(config::MqttConfig cfg);
    ~MosquittoMqttClient() override;

    MosquittoMqttClient(const MosquittoMqttClient&) = delete;
    MosquittoMqttClient& operator=(const MosquittoMqttClient&) = delete;

    bool connect() override;
    void disconnect() override;
    bool isConnected() const override;
    bool publish(const std::string& topic, const std::string& payload, int qos, bool retain) override;

private:
    static void onConnect(struct mosquitto*, void* obj, int rc);
    static void onDisconnect(struct mosquitto*, void* obj, int rc);
    static void onPublish(struct mosquitto*, void* obj, int mid);

    config::MqttConfig cfg_;
    struct mosquitto* mosq_ = nullptr;
    std::atomic<bool> connected_{false};
    bool loopStarted_ = false;

    std::mutex ackMutex_;
    std::condition_variable ackCv_;
    std::optional<int> ackedMid_;
};

}  // namespace amanzi::mqtt
