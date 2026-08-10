#include "config/Config.hpp"

#include <cstdlib>

#include "config/IniParser.hpp"
#include "util/Clock.hpp"

namespace amanzi::config {
namespace {

// Returned by value (rather than reference) to sidestep GCC's
// -Wdangling-reference false positive on functions that take a
// const-reference parameter and return a reference - callers bind the
// result to a `const auto&`, which extends the temporary's lifetime.
IniSection section(const IniDocument& doc, const std::string& name) {
    auto it = doc.find(name);
    return it == doc.end() ? IniSection{} : it->second;
}

std::string requireStr(const IniSection& sec, const std::string& sectionName, const std::string& key) {
    auto it = sec.find(key);
    if (it == sec.end() || it->second.empty()) {
        throw ConfigError("missing required config key '" + sectionName + "." + key + "'");
    }
    return it->second;
}

std::string optStr(const IniSection& sec, const std::string& key, const std::string& fallback) {
    auto it = sec.find(key);
    return (it == sec.end() || it->second.empty()) ? fallback : it->second;
}

double parseDouble(const std::string& section, const std::string& key, const std::string& raw) {
    try {
        size_t consumed = 0;
        double v = std::stod(raw, &consumed);
        if (consumed != raw.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return v;
    } catch (const std::exception&) {
        throw ConfigError("config key '" + section + "." + key + "' is not a valid number: '" + raw + "'");
    }
}

int parseInt(const std::string& section, const std::string& key, const std::string& raw) {
    try {
        size_t consumed = 0;
        int v = std::stoi(raw, &consumed);
        if (consumed != raw.size()) {
            throw std::invalid_argument("trailing characters");
        }
        return v;
    } catch (const std::exception&) {
        throw ConfigError("config key '" + section + "." + key + "' is not a valid integer: '" + raw + "'");
    }
}

bool parseBool(const std::string& section, const std::string& key, const std::string& raw) {
    std::string lower;
    for (char c : raw) lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") return true;
    if (lower == "false" || lower == "0" || lower == "no" || lower == "off") return false;
    throw ConfigError("config key '" + section + "." + key + "' is not a valid boolean: '" + raw + "'");
}

double requireDouble(const IniSection& sec, const std::string& sectionName, const std::string& key) {
    return parseDouble(sectionName, key, requireStr(sec, sectionName, key));
}

int requireInt(const IniSection& sec, const std::string& sectionName, const std::string& key) {
    return parseInt(sectionName, key, requireStr(sec, sectionName, key));
}

int optInt(const IniSection& sec, const std::string& sectionName, const std::string& key, int fallback) {
    auto it = sec.find(key);
    if (it == sec.end() || it->second.empty()) return fallback;
    return parseInt(sectionName, key, it->second);
}

bool optBool(const IniSection& sec, const std::string& sectionName, const std::string& key,
             bool fallback) {
    auto it = sec.find(key);
    if (it == sec.end() || it->second.empty()) return fallback;
    return parseBool(sectionName, key, it->second);
}

void validateTimeOfDay(const std::string& sectionName, const std::string& key, const std::string& v) {
    try {
        amanzi::util::parseHhMmToMinuteOfDay(v);
    } catch (const std::invalid_argument& e) {
        throw ConfigError("config key '" + sectionName + "." + key + "': " + e.what());
    }
}

}  // namespace

AgentConfig loadConfigFromFile(const std::string& path) {
    const IniDocument doc = parseIniFile(path);
    AgentConfig cfg;

    // [device]
    {
        const auto& s = section(doc, "device");
        cfg.device.id = requireStr(s, "device", "id");
    }

    // [sensor]
    {
        const auto& s = section(doc, "sensor");
        cfg.sensor.backend = optStr(s, "backend", cfg.sensor.backend);
        if (cfg.sensor.backend != "simulated" && cfg.sensor.backend != "gpiod") {
            throw ConfigError("config key 'sensor.backend' must be 'simulated' or 'gpiod', got '" +
                               cfg.sensor.backend + "'");
        }
        cfg.sensor.gpio_chip = optStr(s, "gpio_chip", cfg.sensor.gpio_chip);
        cfg.sensor.gpio_pin = optInt(s, "sensor", "gpio_pin", cfg.sensor.gpio_pin);
        cfg.sensor.pulses_per_liter = requireDouble(s, "sensor", "pulses_per_liter");
        if (cfg.sensor.pulses_per_liter <= 0.0) {
            throw ConfigError("config key 'sensor.pulses_per_liter' must be > 0");
        }
        cfg.sensor.sample_interval_ms = optInt(s, "sensor", "sample_interval_ms", cfg.sensor.sample_interval_ms);
        if (cfg.sensor.sample_interval_ms <= 0) {
            throw ConfigError("config key 'sensor.sample_interval_ms' must be > 0");
        }
        if (cfg.sensor.backend == "gpiod" && cfg.sensor.gpio_pin < 0) {
            throw ConfigError("sensor.backend is 'gpiod' but 'sensor.gpio_pin' is not set");
        }
    }

    // [buffer]
    {
        const auto& s = section(doc, "buffer");
        cfg.buffer.db_path = optStr(s, "db_path", cfg.buffer.db_path);
    }

    // [mqtt]
    {
        const auto& s = section(doc, "mqtt");
        cfg.mqtt.enabled = optBool(s, "mqtt", "enabled", cfg.mqtt.enabled);
        if (cfg.mqtt.enabled) {
            cfg.mqtt.host = requireStr(s, "mqtt", "host");
            cfg.mqtt.port = optInt(s, "mqtt", "port", cfg.mqtt.port);
            cfg.mqtt.client_id = optStr(s, "client_id", cfg.device.id);
            cfg.mqtt.username = optStr(s, "username", "");
            cfg.mqtt.password = optStr(s, "password", "");
            cfg.mqtt.tls = optBool(s, "mqtt", "tls", cfg.mqtt.tls);
            cfg.mqtt.ca_cert_path = optStr(s, "ca_cert_path", "");
            cfg.mqtt.client_cert_path = optStr(s, "client_cert_path", "");
            cfg.mqtt.client_key_path = optStr(s, "client_key_path", "");
            cfg.mqtt.keepalive_s = optInt(s, "mqtt", "keepalive_s", cfg.mqtt.keepalive_s);
            cfg.mqtt.qos = optInt(s, "mqtt", "qos", cfg.mqtt.qos);
            if (cfg.mqtt.qos < 0 || cfg.mqtt.qos > 2) {
                throw ConfigError("config key 'mqtt.qos' must be 0, 1 or 2");
            }
            cfg.mqtt.publish_timeout_ms = optInt(s, "mqtt", "publish_timeout_ms", cfg.mqtt.publish_timeout_ms);
            cfg.mqtt.ship_batch_size = optInt(s, "mqtt", "ship_batch_size", cfg.mqtt.ship_batch_size);
            if (cfg.mqtt.ship_batch_size <= 0) {
                throw ConfigError("config key 'mqtt.ship_batch_size' must be > 0");
            }
            cfg.mqtt.reconnect_min_backoff_ms =
                optInt(s, "mqtt", "reconnect_min_backoff_ms", cfg.mqtt.reconnect_min_backoff_ms);
            cfg.mqtt.reconnect_max_backoff_ms =
                optInt(s, "mqtt", "reconnect_max_backoff_ms", cfg.mqtt.reconnect_max_backoff_ms);
        }
    }

    // [detection.leak]
    {
        const auto& s = section(doc, "detection.leak");
        cfg.leak.quiet_window_start = requireStr(s, "detection.leak", "quiet_window_start");
        cfg.leak.quiet_window_end = requireStr(s, "detection.leak", "quiet_window_end");
        validateTimeOfDay("detection.leak", "quiet_window_start", cfg.leak.quiet_window_start);
        validateTimeOfDay("detection.leak", "quiet_window_end", cfg.leak.quiet_window_end);
        cfg.leak.min_flow_lpm = requireDouble(s, "detection.leak", "min_flow_lpm");
        if (cfg.leak.min_flow_lpm < 0.0) {
            throw ConfigError("config key 'detection.leak.min_flow_lpm' must be >= 0");
        }
        cfg.leak.min_sustained_seconds = requireInt(s, "detection.leak", "min_sustained_seconds");
        if (cfg.leak.min_sustained_seconds <= 0) {
            throw ConfigError("config key 'detection.leak.min_sustained_seconds' must be > 0");
        }
    }

    // [detection.burst]
    {
        const auto& s = section(doc, "detection.burst");
        cfg.burst.baseline_window_minutes = requireInt(s, "detection.burst", "baseline_window_minutes");
        if (cfg.burst.baseline_window_minutes <= 0) {
            throw ConfigError("config key 'detection.burst.baseline_window_minutes' must be > 0");
        }
        cfg.burst.burst_multiplier = requireDouble(s, "detection.burst", "burst_multiplier");
        if (cfg.burst.burst_multiplier <= 1.0) {
            throw ConfigError("config key 'detection.burst.burst_multiplier' must be > 1.0");
        }
        cfg.burst.min_baseline_lpm = requireDouble(s, "detection.burst", "min_baseline_lpm");
        if (cfg.burst.min_baseline_lpm <= 0.0) {
            throw ConfigError("config key 'detection.burst.min_baseline_lpm' must be > 0");
        }
        cfg.burst.min_consecutive_seconds = requireInt(s, "detection.burst", "min_consecutive_seconds");
        if (cfg.burst.min_consecutive_seconds <= 0) {
            throw ConfigError("config key 'detection.burst.min_consecutive_seconds' must be > 0");
        }
    }

    // [tamper]
    {
        const auto& s = section(doc, "tamper");
        cfg.tamper.gpio_chip = optStr(s, "gpio_chip", cfg.tamper.gpio_chip);
        cfg.tamper.cable_fault_enabled = optBool(s, "tamper", "cable_fault_enabled", false);
        cfg.tamper.cable_fault_gpio_pin = optInt(s, "tamper", "cable_fault_gpio_pin", -1);
        if (cfg.tamper.cable_fault_enabled && cfg.tamper.cable_fault_gpio_pin < 0) {
            throw ConfigError("tamper.cable_fault_enabled is true but 'tamper.cable_fault_gpio_pin' is not set");
        }
        cfg.tamper.case_tamper_enabled = optBool(s, "tamper", "case_tamper_enabled", false);
        cfg.tamper.case_tamper_gpio_pin = optInt(s, "tamper", "case_tamper_gpio_pin", -1);
        if (cfg.tamper.case_tamper_enabled && cfg.tamper.case_tamper_gpio_pin < 0) {
            throw ConfigError("tamper.case_tamper_enabled is true but 'tamper.case_tamper_gpio_pin' is not set");
        }
        cfg.tamper.power_gap_threshold_s =
            requireInt(s, "tamper", "power_gap_threshold_s");
        if (cfg.tamper.power_gap_threshold_s <= 0) {
            throw ConfigError("config key 'tamper.power_gap_threshold_s' must be > 0");
        }
        cfg.tamper.clock_rollback_tolerance_s =
            requireInt(s, "tamper", "clock_rollback_tolerance_s");
        if (cfg.tamper.clock_rollback_tolerance_s < 0) {
            throw ConfigError("config key 'tamper.clock_rollback_tolerance_s' must be >= 0");
        }
    }

    return cfg;
}

}  // namespace amanzi::config
