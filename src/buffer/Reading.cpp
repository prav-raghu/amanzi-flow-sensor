#include "buffer/Reading.hpp"

#include <stdexcept>

namespace amanzi::buffer {

std::string toString(AlertType type) {
    switch (type) {
        case AlertType::Leak:
            return "leak";
        case AlertType::Burst:
            return "burst";
        case AlertType::Tamper:
            return "tamper";
        case AlertType::Connectivity:
            return "connectivity";
    }
    throw std::invalid_argument("unknown AlertType");
}

AlertType alertTypeFromString(const std::string& s) {
    if (s == "leak") return AlertType::Leak;
    if (s == "burst") return AlertType::Burst;
    if (s == "tamper") return AlertType::Tamper;
    if (s == "connectivity") return AlertType::Connectivity;
    throw std::invalid_argument("unknown alert type string: '" + s + "'");
}

std::string toString(Severity severity) {
    switch (severity) {
        case Severity::Info:
            return "info";
        case Severity::Warning:
            return "warning";
        case Severity::Critical:
            return "critical";
    }
    throw std::invalid_argument("unknown Severity");
}

Severity severityFromString(const std::string& s) {
    if (s == "info") return Severity::Info;
    if (s == "warning") return Severity::Warning;
    if (s == "critical") return Severity::Critical;
    throw std::invalid_argument("unknown severity string: '" + s + "'");
}

}  // namespace amanzi::buffer
