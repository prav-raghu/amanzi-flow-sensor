#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "buffer/Reading.hpp"
#include "buffer/ReadingBuffer.hpp"
#include "config/Config.hpp"
#include "tamper/IGpioInput.hpp"
#include "util/Clock.hpp"

// Detects someone tampering with the installation, distinct from the
// leak/burst detectors (which look at flow shape). Four independent checks,
// each documented with its actual confidence level - this is not a single
// magic "tamper" bit:
//
//  1. Cable-fault loop (optional dedicated GPIO): a supervisory loop wired
//     through the sensor's connector/cable gland. Unambiguous when wired -
//     opening the loop (cutting/unplugging the sensor) is directly
//     observable, independent of flow. Requires hardware not present on a
//     bare YF-S201 wiring; see README hardware notes.
//  2. Case-tamper switch (optional dedicated GPIO): reed/microswitch on the
//     enclosure. Same confidence as (1).
//  3. Power-gap detection (software-only, always on): compares the last
//     timestamp buffered before a restart against the gap until now. A
//     large unexplained gap means the agent was not running/writing for
//     that long - could be a power cut, could be someone pulling power to
//     blind the agent. Best-effort: cannot distinguish the two causes, only
//     surface that a gap happened.
//  4. Clock-rollback detection (software-only, always on): compares
//     monotonic elapsed time against wall-clock elapsed time between polls.
//     Catches the system clock being moved backwards (e.g. to make old
//     buffered rows look "not yet due" or to hide a gap), which the
//     power-gap check alone would not catch on its own.
//
// Network connectivity loss is deliberately NOT "tamper" here: buffering
// already covers it (see mqtt::Shipper) - the agent keeps recording locally
// and ships a `connectivity` alert marking the outage window once it
// reconnects. An attacker cutting the network delays delivery, not data.
namespace amanzi::tamper {

class TamperMonitor {
public:
    TamperMonitor(config::TamperConfig cfg, std::shared_ptr<IGpioInput> cableFaultInput,
                  std::shared_ptr<IGpioInput> caseTamperInput, buffer::ReadingBuffer& buffer);

    // Call once at startup, before the main loop begins. Detects gaps/clock
    // rollback that happened while the process was not running.
    std::vector<buffer::Alert> checkOnStartup(util::SystemTimePoint now);

    // Call periodically (e.g. every sensor tick) while the agent is running.
    std::vector<buffer::Alert> poll(util::SystemTimePoint now);

private:
    config::TamperConfig cfg_;
    std::shared_ptr<IGpioInput> cableFaultInput_;
    std::shared_ptr<IGpioInput> caseTamperInput_;
    buffer::ReadingBuffer& buffer_;

    bool cableFaultActive_ = false;
    bool caseTamperActive_ = false;

    bool haveLast_ = false;
    std::chrono::steady_clock::time_point lastMonotonic_;
    util::SystemTimePoint lastWall_;

    std::optional<buffer::Alert> checkCableFault();
    std::optional<buffer::Alert> checkCaseTamper();
    std::optional<buffer::Alert> checkClockRollback(util::SystemTimePoint now);

    void persistLastSeen(util::SystemTimePoint now);
};

}  // namespace amanzi::tamper
