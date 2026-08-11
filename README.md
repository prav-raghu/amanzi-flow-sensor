# Amanzi Flow Sensor

<p align="left">
  <img
    src="https://res.cloudinary.com/dbqg2azyd/image/upload/v1786455924/2328cb6b-e021-445e-9f8a-75c769952215.png"
    alt="Amanzi Flow Sensor"
    width="250"
  />
</p>

Water leak/burst detection agent for a mains-line flow sensor. Buffers every
reading locally first, runs leak/burst detection against that buffer, and
ships readings and alerts to MQTT once the broker is reachable - so a
dropped network connection (or a dropped power feed) never loses data, only
delays delivery.

C++17, CMake, SQLite for local storage, MQTT (libmosquitto) for delivery.

## Problem statement

Catch burst pipes and slow leaks within hours by monitoring flow
continuously, buffering readings when power/network drops, and shipping
alerts the moment connectivity returns.

## Architecture

```
sensor pulses -> FlowReader -> ReadingBuffer (SQLite, source of truth)
                                     |
                        +------------+------------+
                        |                          |
                DetectionEngine              TamperMonitor
              (leak + burst checks)     (cable/case/power/clock checks)
                        |                          |
                        +------------+------------+
                                     |
                                  Alert -> ReadingBuffer
                                     |
                                  Shipper -> MQTT (ship on reconnect)
```

| Layer | Directory | Responsibility |
|---|---|---|
| Sensor read loop | `src/sensor/` | Counts pulses, converts to L/min via the calibration constant |
| Local buffer | `src/buffer/` | SQLite storage; every reading/alert is written here first, always |
| Detection logic | `src/detection/` | Leak (sustained quiet-window flow) and burst (rolling-baseline multiple) checks, run against buffered readings |
| Tamper protection | `src/tamper/` | Cable-fault / case-open GPIO inputs, power-gap and clock-rollback heuristics |
| Ship on reconnect | `src/mqtt/` | MQTT client abstraction + `Shipper`, which drains the buffer in order once connected |
| Orchestration | `src/agent/`, `src/main.cpp` | Wires the above together into the running agent |
| Config | `src/config/`, `config/` | INI parsing + validation; all thresholds live in the config file, not in code |

Everything hardware- or network-facing sits behind a small interface
(`IPulseCounter`, `IGpioInput`, `IMqttClient`), each with a simulated
implementation - the whole agent runs and is fully testable without any
hardware or a live broker.

## Detection logic

Both detectors are edge-triggered: they fire once when a condition starts
and once (at Info severity) when it clears, rather than repeating every
tick while it holds. See `src/detection/SustainedConditionTracker.hpp`.

- **Leak** (`src/detection/LeakDetector.*`): flags flow above
  `detection.leak.min_flow_lpm` that stays uninterrupted for at least
  `min_sustained_seconds`, but only while inside the configured quiet
  window (`quiet_window_start`/`quiet_window_end`, wraps past midnight
  correctly). Nothing should be drawing water at 2am; if something is, for
  long enough that it isn't just an ice-maker cycle, that's a leak.
- **Burst** (`src/detection/BurstDetector.*`): maintains a rolling baseline
  (average of "active" - i.e. above-floor - flow over
  `baseline_window_minutes`) and flags flow exceeding
  `burst_multiplier x baseline` for at least `min_consecutive_seconds`.
  The baseline is frozen the moment flow goes above threshold, so an
  in-progress burst can't drag its own baseline up and mask itself. A
  configurable floor (`min_baseline_lpm`) stops a near-zero overnight
  baseline from turning any trickle into "a burst".

These are unit tested extensively (`tests/test_leak_detector.cpp`,
`tests/test_burst_detector.cpp`, plus the shared state machine and rolling
baseline in isolation) since false positives here are the annoying failure
mode.

## Tamper protection

Four independent mechanisms, each with an honestly-stated confidence level
- this is not a single magic "tamper" bit. See
`src/tamper/TamperMonitor.hpp` for the full writeup.

1. **Cable-fault loop** (optional dedicated GPIO, `tamper.cable_fault_*`):
   a supervisory continuity loop wired through the sensor's cable/connector.
   Unambiguous when wired - opening the loop (cutting or unplugging the
   sensor) is directly observable, independent of flow. This needs wiring
   beyond a bare YF-S201 (see "Hardware" below); leave it disabled if you
   haven't wired it.
2. **Case-tamper switch** (optional dedicated GPIO, `tamper.case_tamper_*`):
   a reed/microswitch on the enclosure. Same confidence as (1).
3. **Power-gap detection** (software-only, always on): on startup, compares
   the last timestamp buffered before the restart against the gap until
   now (`tamper.power_gap_threshold_s`). A large unexplained gap means the
   agent wasn't running/writing for that long - could be a power cut,
   could be someone pulling power to blind the agent. Best-effort: this
   can't distinguish the two, only surface that a gap happened.
4. **Clock-rollback detection** (software-only, always on): compares
   monotonic elapsed time against wall-clock elapsed time, both on startup
   (against the last-seen timestamp) and continuously while running.
   Catches the system clock being moved backwards, e.g. to make buffered
   rows look "not yet due" or to hide a gap - something the power-gap
   check alone wouldn't catch on its own.

**Network connectivity loss is deliberately *not* treated as tamper.**
Buffering already covers it: the agent keeps recording locally regardless
of MQTT state, and once it reconnects, `Agent` raises a `connectivity`
alert marking the outage window (see `src/agent/Agent.cpp`). An attacker
cutting the network delays delivery of evidence, they don't destroy it -
and the outage itself becomes visible as soon as the link is back.

## MQTT

Topics: `telemetry/water/{device_id}/reading` and
`telemetry/water/{device_id}/alert` (`src/mqtt/Topics.*`).

Reading payload:
```json
{"device_id":"amanzi-01","reading_id":123,"ts":"2026-08-10T02:15:30.123Z","flow_lpm":3.42,"pulse_count":57}
```

Alert payload:
```json
{"device_id":"amanzi-01","alert_id":45,"ts":"2026-08-10T02:15:30.123Z","type":"burst","subtype":"flow_spike","severity":"critical","message":"...","value":42.1,"threshold":15.0}
```
`type` is one of `leak` / `burst` / `tamper` / `connectivity`; `subtype`
distinguishes events within a type (e.g. `cable_fault`, `power_gap`,
`flow_spike`, `flow_spike_cleared`, `restored`). Notification delivery
(WhatsApp/Telegram/email/etc.) is out of scope for this agent by design -
that's a downstream subscriber to the `alert` topic, not this agent's job.

`Shipper` (`src/mqtt/Shipper.*`) drains unshipped readings, then unshipped
alerts, oldest-first, marking each row shipped only after `publish()`
confirms delivery (QoS 1 blocks for the broker's ack, bounded by
`mqtt.publish_timeout_ms`). If a publish fails mid-batch, shipping stops
immediately rather than skipping ahead, so ordering is preserved. Shipped
rows are marked, never deleted - the local buffer keeps full history.

## Hardware

- Hall-effect flow sensor (YF-S201 or similar) inline on the mains,
  pulse output into a GPIO pin on the SBC running this agent.
- `pulses_per_liter` in the config is the sensor's calibration constant
  (450 is the commonly quoted YF-S201 figure; verify against your own
  sensor before trusting absolute L/min).
- Optional pressure sensor downstream as a second signal, to reduce false
  positives (flow without a pressure drop reads differently than a genuine
  burst) - not wired into detection logic in v1, noted for a future
  iteration.
- Optional tamper hardware, for the two GPIO-based tamper checks above:
  a normally-closed loop wired through the sensor cable/connector (cable
  fault), and/or a reed/microswitch on the enclosure lid (case tamper).
  Both are simple digital inputs - see `src/tamper/GpiodGpioInput.*`.
- Board choice (Raspberry Pi vs. ESP32-class) is still open; the sensor
  read loop and GPIO tamper inputs are behind `libgpiod`, which targets
  Linux SBCs (Raspberry Pi and similar) - an ESP32 build would need a
  different `IPulseCounter`/`IGpioInput` backend, but the rest of the
  agent (buffer, detection, MQTT, tamper logic) is unaffected either way.

## Building

Dependencies: a C++17 compiler, CMake >= 3.16, SQLite3 dev headers, and
optionally `libmosquitto-dev` (real MQTT backend) and `libgpiod-dev` (real
GPIO backend). On Debian/Ubuntu/Raspberry Pi OS:

```sh
sudo apt install build-essential cmake libsqlite3-dev libmosquitto-dev libgpiod-dev
# for the test suite:
sudo apt install catch2
```

If `libmosquitto-dev` or `libgpiod-dev` aren't present, CMake configures
successfully anyway and just builds without that backend (a warning says
so) - the agent still runs, in buffer-only / simulated-sensor mode. Same
for Catch2: without it, the main build still succeeds and the test target
is skipped with a warning.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
```

This produces `build/src/amanzi_agent` and, if Catch2 was found,
`build/tests/amanzi_tests`.

## Running

```sh
./build/src/amanzi_agent --config config/default.ini
```

Copy `config/default.ini` per device (e.g. to `/etc/amanzi/agent.ini`),
set `device.id`, and tune the `[detection.leak]` / `[detection.burst]` /
`[tamper]` sections - every threshold is read from this file, nothing is
hardcoded in the source. See the comments in `config/default.ini` for what
each key means.

To try it without any hardware or a broker, run in demo mode - it injects
a synthetic idle -> burst -> idle flow pattern into the simulated sensor
backend so you can watch buffering, burst detection, and shipping happen:

```sh
./build/src/amanzi_agent --config config/default.ini --demo
```

(Point `mqtt.host`/`mqtt.port` at a local `mosquitto` broker, or set
`mqtt.enabled = false` to just watch it buffer.)

A `systemd` unit is provided at `scripts/amanzi-flow-agent.service` for a
persistent deployment.

## Testing

```sh
cmake --build build -j
./build/tests/amanzi_tests          # or: ctest --test-dir build
```

`tests/` covers the INI parser and config validation, the shared
sustained-condition state machine, the rolling baseline, both detectors
(including edge cases: interrupted conditions, quiet-window boundaries,
baseline freezing during a burst), the SQLite buffer (round-trip, ordering,
shipped-not-deleted), the tamper monitor (all four mechanisms), and the
shipper (ordering, partial-batch failure, batching, reconnect behavior) -
via a `FakeMqttClient` test double, so none of it needs a live broker.

## MVP scope (v1)

Single sensor, single quiet-window leak check, single burst threshold
check, all thresholds config-driven.

**Explicitly out of scope for v1:** notification delivery
(WhatsApp/Telegram/email - a downstream MQTT subscriber's job, not this
agent's), multi-sensor/multi-property support, and auto-shutoff valve
control.
