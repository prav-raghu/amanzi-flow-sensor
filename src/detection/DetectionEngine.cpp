#include "detection/DetectionEngine.hpp"

namespace amanzi::detection {

DetectionEngine::DetectionEngine(config::LeakDetectionConfig leakCfg, config::BurstDetectionConfig burstCfg)
    : leak_(std::move(leakCfg)), burst_(std::move(burstCfg)) {}

std::vector<buffer::Alert> DetectionEngine::update(const buffer::Reading& r) {
    std::vector<buffer::Alert> alerts;
    if (auto a = leak_.update(r)) alerts.push_back(*a);
    if (auto a = burst_.update(r)) alerts.push_back(*a);
    return alerts;
}

}  // namespace amanzi::detection
