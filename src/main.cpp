#include <atomic>
#include <csignal>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <thread>

#include "agent/Agent.hpp"
#include "buffer/ReadingBuffer.hpp"
#include "config/Config.hpp"
#include "config/IniParser.hpp"
#include "detection/DetectionEngine.hpp"
#include "mqtt/IMqttClient.hpp"
#include "mqtt/NullMqttClient.hpp"
#include "mqtt/Shipper.hpp"
#include "sensor/FlowReader.hpp"
#include "sensor/IPulseCounter.hpp"
#include "sensor/SimulatedPulseCounter.hpp"
#include "tamper/IGpioInput.hpp"
#include "tamper/SimulatedGpioInput.hpp"
#include "tamper/TamperMonitor.hpp"
#include "util/Logger.hpp"

#ifdef AMANZI_ENABLE_GPIOD
#include "sensor/GpiodPulseCounter.hpp"
#include "tamper/GpiodGpioInput.hpp"
#endif

#ifdef AMANZI_ENABLE_MOSQUITTO
#include "mqtt/MosquittoMqttClient.hpp"
#endif

namespace {

std::atomic<bool> g_stopRequested{false};

void onSignal(int /*signum*/) { g_stopRequested.store(true); }

void printUsage(const char* argv0) {
    std::cout << "Usage: " << argv0 << " [--config PATH] [--demo] [--help]\n"
              << "  --config PATH  Path to the agent's INI config file (default: config/default.ini)\n"
              << "  --demo         Inject a synthetic flow pattern (idle -> burst -> idle) instead of\n"
              << "                 reading real hardware; only meaningful with sensor.backend=simulated.\n";
}

// Feeds a synthetic flow pattern into a SimulatedPulseCounter so the agent
// can be demonstrated end-to-end (buffering, burst detection, shipping)
// without any hardware attached. Runs until stopRequested is set.
void runDemoGenerator(amanzi::sensor::SimulatedPulseCounter& counter, double pulsesPerLiter,
                       const std::atomic<bool>& stopRequested) {
    using namespace std::chrono_literals;
    amanzi::util::logInfo("demo: generating synthetic flow (idle -> burst -> idle, repeating)");
    int second = 0;
    while (!stopRequested.load()) {
        // 0-19s: light intermittent household use (~1.5 L/min). 20-39s: a
        // burst (~20 L/min, well above the default 3x baseline threshold).
        // 40-59s: back to idle. Repeats every 60s.
        const int phase = second % 60;
        double lpm = 0.0;
        if (phase < 20) {
            lpm = (phase % 5 == 0) ? 1.5 : 0.0;
        } else if (phase < 40) {
            lpm = 20.0;
        }
        const double pulsesPerSecond = (lpm / 60.0) * pulsesPerLiter;
        counter.injectPulses(static_cast<uint64_t>(pulsesPerSecond));
        std::this_thread::sleep_for(1s);
        ++second;
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::string configPath = "config/default.ini";
    bool demo = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--config" && i + 1 < argc) {
            configPath = argv[++i];
        } else if (arg == "--demo") {
            demo = true;
        } else {
            std::cerr << "Unknown argument: " << arg << "\n";
            printUsage(argv[0]);
            return 2;
        }
    }

    amanzi::config::AgentConfig cfg;
    try {
        cfg = amanzi::config::loadConfigFromFile(configPath);
    } catch (const std::exception& e) {
        std::cerr << "Failed to load config '" << configPath << "': " << e.what() << "\n";
        return 1;
    }

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    try {
        amanzi::buffer::ReadingBuffer buffer(cfg.buffer.db_path);

        // --- Sensor backend -----------------------------------------------
        std::unique_ptr<amanzi::sensor::IPulseCounter> pulseCounter;
        amanzi::sensor::SimulatedPulseCounter* simCounter = nullptr;
        if (cfg.sensor.backend == "gpiod") {
#ifdef AMANZI_ENABLE_GPIOD
            pulseCounter = std::make_unique<amanzi::sensor::GpiodPulseCounter>(
                cfg.sensor.gpio_chip, static_cast<unsigned int>(cfg.sensor.gpio_pin));
#else
            amanzi::util::logError("sensor.backend is 'gpiod' but this build has no libgpiod support "
                                    "(install libgpiod-dev and reconfigure). Falling back to simulated.");
            auto sim = std::make_unique<amanzi::sensor::SimulatedPulseCounter>();
            simCounter = sim.get();
            pulseCounter = std::move(sim);
#endif
        } else {
            auto sim = std::make_unique<amanzi::sensor::SimulatedPulseCounter>();
            simCounter = sim.get();
            pulseCounter = std::move(sim);
        }
        pulseCounter->start();

        std::thread demoThread;
        if (demo) {
            if (!simCounter) {
                amanzi::util::logWarning("--demo has no effect with sensor.backend=gpiod");
            } else {
                demoThread = std::thread(runDemoGenerator, std::ref(*simCounter), cfg.sensor.pulses_per_liter,
                                          std::cref(g_stopRequested));
            }
        }

        amanzi::sensor::FlowReader flowReader(*pulseCounter, cfg.sensor.pulses_per_liter);

        // --- Tamper GPIO inputs --------------------------------------------
        std::shared_ptr<amanzi::tamper::IGpioInput> cableFaultInput;
        std::shared_ptr<amanzi::tamper::IGpioInput> caseTamperInput;
        if (cfg.tamper.cable_fault_enabled) {
#ifdef AMANZI_ENABLE_GPIOD
            cableFaultInput = std::make_shared<amanzi::tamper::GpiodGpioInput>(
                cfg.tamper.gpio_chip, static_cast<unsigned int>(cfg.tamper.cable_fault_gpio_pin));
#else
            amanzi::util::logWarning("tamper.cable_fault_enabled is true but this build has no libgpiod "
                                      "support; cable-fault detection is disabled.");
#endif
        }
        if (cfg.tamper.case_tamper_enabled) {
#ifdef AMANZI_ENABLE_GPIOD
            caseTamperInput = std::make_shared<amanzi::tamper::GpiodGpioInput>(
                cfg.tamper.gpio_chip, static_cast<unsigned int>(cfg.tamper.case_tamper_gpio_pin));
#else
            amanzi::util::logWarning("tamper.case_tamper_enabled is true but this build has no libgpiod "
                                      "support; case-tamper detection is disabled.");
#endif
        }

        amanzi::tamper::TamperMonitor tamperMonitor(cfg.tamper, cableFaultInput, caseTamperInput, buffer);
        amanzi::detection::DetectionEngine detectionEngine(cfg.leak, cfg.burst);

        // --- MQTT backend ----------------------------------------------------
        std::unique_ptr<amanzi::mqtt::IMqttClient> mqttClient;
        if (cfg.mqtt.enabled) {
#ifdef AMANZI_ENABLE_MOSQUITTO
            mqttClient = std::make_unique<amanzi::mqtt::MosquittoMqttClient>(cfg.mqtt);
#else
            amanzi::util::logError("mqtt.enabled is true but this build has no libmosquitto support "
                                    "(install libmosquitto-dev and reconfigure). Readings will only be "
                                    "buffered locally, never shipped.");
            mqttClient = std::make_unique<amanzi::mqtt::NullMqttClient>();
#endif
        } else {
            amanzi::util::logInfo("mqtt.enabled is false; running in buffer-only mode.");
            mqttClient = std::make_unique<amanzi::mqtt::NullMqttClient>();
        }

        amanzi::mqtt::Shipper shipper(buffer, *mqttClient, cfg.device.id, cfg.mqtt.ship_batch_size, cfg.mqtt.qos);

        amanzi::agent::Agent agent(flowReader, buffer, std::move(detectionEngine), std::move(tamperMonitor),
                                    std::move(shipper), std::chrono::milliseconds(cfg.sensor.sample_interval_ms));

        amanzi::util::logInfo("amanzi-flow-sensor agent starting: device=" + cfg.device.id +
                               " db=" + cfg.buffer.db_path);
        agent.runStartupChecks();
        agent.run(g_stopRequested);

        amanzi::util::logInfo("shutting down");
        g_stopRequested.store(true);
        if (demoThread.joinable()) demoThread.join();
        pulseCounter->stop();
        mqttClient->disconnect();
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
