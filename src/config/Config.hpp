#pragma once

#include <stdexcept>
#include <string>

namespace amanzi::config {

class ConfigError : public std::runtime_error {
public:
    explicit ConfigError(const std::string& msg) : std::runtime_error(msg) {}
};

struct DeviceConfig {
    std::string id;  // used in MQTT topics and payloads, e.g. "amanzi-01"
};

struct SensorConfig {
    std::string backend = "simulated";  // "simulated" | "gpiod"
    std::string gpio_chip = "gpiochip0";
    int gpio_pin = -1;
    double pulses_per_liter = 450.0;  // sensor calibration constant (YF-S201 default)
    int sample_interval_ms = 1000;
};

struct BufferConfig {
    std::string db_path = "amanzi.db";
};

struct MqttConfig {
    bool enabled = true;
    std::string host = "localhost";
    int port = 1883;
    std::string client_id;
    std::string username;
    std::string password;
    bool tls = false;
    std::string ca_cert_path;
    std::string client_cert_path;
    std::string client_key_path;
    int keepalive_s = 60;
    int qos = 1;
    int publish_timeout_ms = 5000;
    int ship_batch_size = 50;
    int reconnect_min_backoff_ms = 1000;
    int reconnect_max_backoff_ms = 60000;
};

struct LeakDetectionConfig {
    std::string quiet_window_start = "02:00";  // HH:MM, local time
    std::string quiet_window_end = "04:00";
    double min_flow_lpm = 0.5;    // flow above this counts as "non-zero" (ignores sensor noise)
    int min_sustained_seconds = 300;  // must persist this long, uninterrupted, to flag a leak
};

struct BurstDetectionConfig {
    int baseline_window_minutes = 15;
    double burst_multiplier = 3.0;
    double min_baseline_lpm = 1.0;  // floor so a near-zero baseline can't make everything "a burst"
    int min_consecutive_seconds = 10;
};

struct TamperConfig {
    bool cable_fault_enabled = false;
    std::string gpio_chip = "gpiochip0";
    int cable_fault_gpio_pin = -1;
    bool case_tamper_enabled = false;
    int case_tamper_gpio_pin = -1;
    int power_gap_threshold_s = 600;      // unexplained gap in buffered readings on restart
    int clock_rollback_tolerance_s = 5;   // slack before a backward clock jump is flagged
};

struct AgentConfig {
    DeviceConfig device;
    SensorConfig sensor;
    BufferConfig buffer;
    MqttConfig mqtt;
    LeakDetectionConfig leak;
    BurstDetectionConfig burst;
    TamperConfig tamper;
};

// Loads and validates an agent config from an INI file. Throws ConfigError
// with a descriptive message (including which key is missing/invalid) on
// any problem. Detection and tamper thresholds are read only from the file
// (see config/default.ini) - there are no compiled-in threshold values.
AgentConfig loadConfigFromFile(const std::string& path);

}  // namespace amanzi::config
