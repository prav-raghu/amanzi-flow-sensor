#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <filesystem>
#include <fstream>

#include "config/Config.hpp"

using namespace amanzi::config;

namespace {

std::string writeTempIni(const std::string& contents) {
    static std::atomic<int> counter{0};
    const auto path = std::filesystem::temp_directory_path() /
                       ("amanzi_test_config_" + std::to_string(counter++) + ".ini");
    std::ofstream out(path);
    out << contents;
    out.close();
    return path.string();
}

// A complete, valid config - individual tests mutate/remove pieces of this.
const char* kMinimalValid = R"ini(
[device]
id = test-device

[sensor]
pulses_per_liter = 450

[mqtt]
enabled = false

[detection.leak]
quiet_window_start = 02:00
quiet_window_end = 04:00
min_flow_lpm = 0.5
min_sustained_seconds = 300

[detection.burst]
baseline_window_minutes = 15
burst_multiplier = 3.0
min_baseline_lpm = 1.0
min_consecutive_seconds = 10

[tamper]
power_gap_threshold_s = 600
clock_rollback_tolerance_s = 5
)ini";

}  // namespace

TEST_CASE("loads a complete valid config with expected values", "[config]") {
    const auto cfg = loadConfigFromFile(writeTempIni(kMinimalValid));
    CHECK(cfg.device.id == "test-device");
    CHECK(cfg.sensor.pulses_per_liter == 450.0);
    CHECK(cfg.sensor.backend == "simulated");  // default
    CHECK(cfg.mqtt.enabled == false);
    CHECK(cfg.leak.quiet_window_start == "02:00");
    CHECK(cfg.leak.min_sustained_seconds == 300);
    CHECK(cfg.burst.burst_multiplier == 3.0);
    CHECK(cfg.tamper.power_gap_threshold_s == 600);
}

TEST_CASE("missing device.id is rejected", "[config]") {
    const std::string ini = R"ini(
[sensor]
pulses_per_liter = 450
[mqtt]
enabled = false
[detection.leak]
quiet_window_start = 02:00
quiet_window_end = 04:00
min_flow_lpm = 0.5
min_sustained_seconds = 300
[detection.burst]
baseline_window_minutes = 15
burst_multiplier = 3.0
min_baseline_lpm = 1.0
min_consecutive_seconds = 10
[tamper]
power_gap_threshold_s = 600
clock_rollback_tolerance_s = 5
)ini";
    CHECK_THROWS_AS(loadConfigFromFile(writeTempIni(ini)), ConfigError);
}

TEST_CASE("missing detection thresholds are rejected, not silently defaulted", "[config]") {
    const std::string ini = R"ini(
[device]
id = test-device
[sensor]
pulses_per_liter = 450
[mqtt]
enabled = false
[detection.burst]
baseline_window_minutes = 15
burst_multiplier = 3.0
min_baseline_lpm = 1.0
min_consecutive_seconds = 10
[tamper]
power_gap_threshold_s = 600
clock_rollback_tolerance_s = 5
)ini";
    // [detection.leak] entirely absent.
    CHECK_THROWS_AS(loadConfigFromFile(writeTempIni(ini)), ConfigError);
}

TEST_CASE("burst_multiplier must be greater than 1.0", "[config]") {
    std::string ini = kMinimalValid;
    const auto pos = ini.find("burst_multiplier = 3.0");
    REQUIRE(pos != std::string::npos);
    ini.replace(pos, std::string("burst_multiplier = 3.0").size(), "burst_multiplier = 0.5");
    CHECK_THROWS_AS(loadConfigFromFile(writeTempIni(ini)), ConfigError);
}

TEST_CASE("malformed quiet window time is rejected", "[config]") {
    std::string ini = kMinimalValid;
    const auto pos = ini.find("quiet_window_start = 02:00");
    REQUIRE(pos != std::string::npos);
    ini.replace(pos, std::string("quiet_window_start = 02:00").size(), "quiet_window_start = 2am");
    CHECK_THROWS_AS(loadConfigFromFile(writeTempIni(ini)), ConfigError);
}

TEST_CASE("non-numeric threshold is rejected", "[config]") {
    std::string ini = kMinimalValid;
    const auto pos = ini.find("min_flow_lpm = 0.5");
    REQUIRE(pos != std::string::npos);
    ini.replace(pos, std::string("min_flow_lpm = 0.5").size(), "min_flow_lpm = not-a-number");
    CHECK_THROWS_AS(loadConfigFromFile(writeTempIni(ini)), ConfigError);
}

TEST_CASE("gpiod backend requires a gpio_pin", "[config]") {
    std::string ini = kMinimalValid;
    const auto pos = ini.find("[sensor]\npulses_per_liter = 450");
    REQUIRE(pos != std::string::npos);
    ini.replace(pos, std::string("[sensor]\npulses_per_liter = 450").size(),
                "[sensor]\nbackend = gpiod\npulses_per_liter = 450");
    CHECK_THROWS_AS(loadConfigFromFile(writeTempIni(ini)), ConfigError);
}

TEST_CASE("mqtt host required only when mqtt is enabled", "[config]") {
    std::string ini = kMinimalValid;
    const auto pos = ini.find("[mqtt]\nenabled = false");
    REQUIRE(pos != std::string::npos);
    ini.replace(pos, std::string("[mqtt]\nenabled = false").size(), "[mqtt]\nenabled = true");
    CHECK_THROWS_AS(loadConfigFromFile(writeTempIni(ini)), ConfigError);
}

TEST_CASE("throws for a missing config file", "[config]") {
    CHECK_THROWS(loadConfigFromFile("/nonexistent/path/agent.ini"));
}
