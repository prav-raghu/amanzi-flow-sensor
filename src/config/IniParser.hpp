#pragma once

#include <map>
#include <stdexcept>
#include <string>

// Tiny INI parser used for the agent's config file. Deliberately simple and
// dependency-free rather than pulling in a JSON/YAML library:
//   [section.subsection]
//   key = value
//   # comment
//   ; also a comment
// Leading/trailing whitespace on keys and values is trimmed. Keys that
// appear before any [section] header live in the "" (empty-string) section.
// Duplicate keys within a section: last one wins.
namespace amanzi::config {

class IniParseError : public std::runtime_error {
public:
    explicit IniParseError(const std::string& msg) : std::runtime_error(msg) {}
};

using IniSection = std::map<std::string, std::string>;
using IniDocument = std::map<std::string, IniSection>;

IniDocument parseIniString(const std::string& text);
IniDocument parseIniFile(const std::string& path);

}  // namespace amanzi::config
