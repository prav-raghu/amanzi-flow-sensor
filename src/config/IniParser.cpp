#include "config/IniParser.hpp"

#include <fstream>
#include <sstream>

namespace amanzi::config {
namespace {

std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

}  // namespace

IniDocument parseIniString(const std::string& text) {
    IniDocument doc;
    std::string currentSection;
    doc[currentSection] = {};

    std::istringstream stream(text);
    std::string rawLine;
    int lineNo = 0;
    while (std::getline(stream, rawLine)) {
        ++lineNo;
        const std::string line = trim(rawLine);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        if (line.front() == '[') {
            if (line.back() != ']') {
                throw IniParseError("line " + std::to_string(lineNo) + ": unterminated section header");
            }
            currentSection = trim(line.substr(1, line.size() - 2));
            if (currentSection.empty()) {
                throw IniParseError("line " + std::to_string(lineNo) + ": empty section name");
            }
            doc.emplace(currentSection, IniSection{});
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            throw IniParseError("line " + std::to_string(lineNo) + ": expected 'key = value', got '" +
                                 line + "'");
        }
        const std::string key = trim(line.substr(0, eq));
        std::string value = trim(line.substr(eq + 1));
        // Strip a single matching pair of surrounding quotes, if present.
        if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                                   (value.front() == '\'' && value.back() == '\''))) {
            value = value.substr(1, value.size() - 2);
        }
        if (key.empty()) {
            throw IniParseError("line " + std::to_string(lineNo) + ": empty key");
        }
        doc[currentSection][key] = value;
    }
    return doc;
}

IniDocument parseIniFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw IniParseError("could not open config file: " + path);
    }
    std::ostringstream buf;
    buf << file.rdbuf();
    try {
        return parseIniString(buf.str());
    } catch (const IniParseError& e) {
        throw IniParseError(path + ": " + e.what());
    }
}

}  // namespace amanzi::config
