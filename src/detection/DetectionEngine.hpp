#pragma once

#include <vector>

#include "buffer/Reading.hpp"
#include "config/Config.hpp"
#include "detection/BurstDetector.hpp"
#include "detection/LeakDetector.hpp"

// Ties the leak and burst detectors together. Fed one buffered reading at a
// time, in chronological order, by the agent's main loop right after that
// reading is persisted - i.e. detection always runs against what actually
// made it into the buffer, never against raw pulses directly.
namespace amanzi::detection {

class DetectionEngine {
public:
    DetectionEngine(config::LeakDetectionConfig leakCfg, config::BurstDetectionConfig burstCfg);

    // Returns 0-2 alerts produced by this reading (leak and/or burst may
    // each independently start or clear on the same reading).
    std::vector<buffer::Alert> update(const buffer::Reading& r);

private:
    LeakDetector leak_;
    BurstDetector burst_;
};

}  // namespace amanzi::detection
