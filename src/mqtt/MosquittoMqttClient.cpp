#include "mqtt/MosquittoMqttClient.hpp"

#include <mosquitto.h>

#include <stdexcept>

#include "util/Logger.hpp"

namespace amanzi::mqtt {

MosquittoMqttClient::MosquittoMqttClient(config::MqttConfig cfg) : cfg_(std::move(cfg)) {
    mosquitto_lib_init();

    mosq_ = mosquitto_new(cfg_.client_id.c_str(), /*clean_session=*/true, this);
    if (!mosq_) {
        mosquitto_lib_cleanup();
        throw std::runtime_error("mosquitto: mosquitto_new() failed");
    }

    if (!cfg_.username.empty()) {
        mosquitto_username_pw_set(mosq_, cfg_.username.c_str(),
                                   cfg_.password.empty() ? nullptr : cfg_.password.c_str());
    }

    if (cfg_.tls) {
        const char* ca = cfg_.ca_cert_path.empty() ? nullptr : cfg_.ca_cert_path.c_str();
        const char* cert = cfg_.client_cert_path.empty() ? nullptr : cfg_.client_cert_path.c_str();
        const char* key = cfg_.client_key_path.empty() ? nullptr : cfg_.client_key_path.c_str();
        if (mosquitto_tls_set(mosq_, ca, nullptr, cert, key, nullptr) != MOSQ_ERR_SUCCESS) {
            mosquitto_destroy(mosq_);
            mosq_ = nullptr;
            mosquitto_lib_cleanup();
            throw std::runtime_error("mosquitto: tls_set() failed - check mqtt.ca_cert_path / "
                                      "client_cert_path / client_key_path");
        }
    }

    mosquitto_connect_callback_set(mosq_, &MosquittoMqttClient::onConnect);
    mosquitto_disconnect_callback_set(mosq_, &MosquittoMqttClient::onDisconnect);
    mosquitto_publish_callback_set(mosq_, &MosquittoMqttClient::onPublish);
}

MosquittoMqttClient::~MosquittoMqttClient() {
    disconnect();
    if (mosq_) {
        mosquitto_destroy(mosq_);
        mosq_ = nullptr;
    }
    mosquitto_lib_cleanup();
}

bool MosquittoMqttClient::connect() {
    if (connected_.load()) return true;

    if (!loopStarted_) {
        if (mosquitto_loop_start(mosq_) != MOSQ_ERR_SUCCESS) {
            util::logError("mosquitto: failed to start network loop thread");
            return false;
        }
        loopStarted_ = true;
    }

    const int rc = mosquitto_connect(mosq_, cfg_.host.c_str(), cfg_.port, cfg_.keepalive_s);
    if (rc != MOSQ_ERR_SUCCESS) {
        util::logWarning(std::string("mosquitto: connect() failed: ") + mosquitto_strerror(rc));
        return false;
    }
    // mosquitto_connect() only performs the synchronous TCP-level connect;
    // the CONNACK is processed by the loop thread and flips `connected_`
    // via onConnect shortly after this returns. Callers should check
    // isConnected() on a subsequent tick rather than assume connect()
    // returning true means the broker session is already up.
    return connected_.load();
}

void MosquittoMqttClient::disconnect() {
    if (loopStarted_) {
        mosquitto_disconnect(mosq_);
        mosquitto_loop_stop(mosq_, false);
        loopStarted_ = false;
    }
    connected_.store(false);
}

bool MosquittoMqttClient::isConnected() const { return connected_.load(); }

bool MosquittoMqttClient::publish(const std::string& topic, const std::string& payload, int qos,
                                   bool retain) {
    if (!connected_.load()) return false;

    int mid = 0;
    const int rc = mosquitto_publish(mosq_, &mid, topic.c_str(), static_cast<int>(payload.size()),
                                      payload.data(), qos, retain);
    if (rc != MOSQ_ERR_SUCCESS) {
        util::logWarning(std::string("mosquitto: publish() failed: ") + mosquitto_strerror(rc));
        return false;
    }
    if (qos == 0) {
        // MQTT QoS 0 has no acknowledgement in the protocol; handing it to
        // the client library is the best confirmation available.
        return true;
    }

    std::unique_lock<std::mutex> lock(ackMutex_);
    const bool acked = ackCv_.wait_for(lock, std::chrono::milliseconds(cfg_.publish_timeout_ms), [&] {
        return ackedMid_.has_value() && *ackedMid_ == mid;
    });
    if (acked) {
        ackedMid_.reset();
        return true;
    }
    util::logWarning("mosquitto: publish ack timed out for mid " + std::to_string(mid) + " on topic " + topic);
    return false;
}

void MosquittoMqttClient::onConnect(struct mosquitto*, void* obj, int rc) {
    auto* self = static_cast<MosquittoMqttClient*>(obj);
    self->connected_.store(rc == 0);
    if (rc != 0) {
        util::logWarning(std::string("mosquitto: broker rejected connection: ") + mosquitto_connack_string(rc));
    }
}

void MosquittoMqttClient::onDisconnect(struct mosquitto*, void* obj, int /*rc*/) {
    static_cast<MosquittoMqttClient*>(obj)->connected_.store(false);
}

void MosquittoMqttClient::onPublish(struct mosquitto*, void* obj, int mid) {
    auto* self = static_cast<MosquittoMqttClient*>(obj);
    {
        std::lock_guard<std::mutex> lock(self->ackMutex_);
        self->ackedMid_ = mid;
    }
    self->ackCv_.notify_all();
}

}  // namespace amanzi::mqtt
