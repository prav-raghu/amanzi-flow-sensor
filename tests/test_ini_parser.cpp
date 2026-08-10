#include <catch2/catch_test_macros.hpp>

#include "config/IniParser.hpp"

using namespace amanzi::config;

TEST_CASE("parses top-level and sectioned keys", "[ini]") {
    const auto doc = parseIniString(R"ini(
top = value

[section]
key = 1
other = hello world
)ini");

    REQUIRE(doc.at("").at("top") == "value");
    REQUIRE(doc.at("section").at("key") == "1");
    REQUIRE(doc.at("section").at("other") == "hello world");
}

TEST_CASE("supports dotted section names", "[ini]") {
    const auto doc = parseIniString("[detection.leak]\nmin_flow_lpm = 0.5\n");
    REQUIRE(doc.at("detection.leak").at("min_flow_lpm") == "0.5");
}

TEST_CASE("ignores comments and blank lines", "[ini]") {
    const auto doc = parseIniString(R"ini(
# a comment
; also a comment

[section]
   # indented comment
key = value  # not treated as inline comment, kept verbatim
)ini");
    REQUIRE(doc.at("section").at("key") == "value  # not treated as inline comment, kept verbatim");
}

TEST_CASE("trims whitespace around keys and values", "[ini]") {
    const auto doc = parseIniString("[s]\n  key   =   value  \n");
    REQUIRE(doc.at("s").at("key") == "value");
}

TEST_CASE("strips a single matching pair of surrounding quotes", "[ini]") {
    const auto doc = parseIniString("[s]\nkey = \"quoted value\"\nother = 'single'\n");
    REQUIRE(doc.at("s").at("key") == "quoted value");
    REQUIRE(doc.at("s").at("other") == "single");
}

TEST_CASE("later duplicate keys win", "[ini]") {
    const auto doc = parseIniString("[s]\nkey = first\nkey = second\n");
    REQUIRE(doc.at("s").at("key") == "second");
}

TEST_CASE("empty values are allowed", "[ini]") {
    const auto doc = parseIniString("[s]\nkey =\n");
    REQUIRE(doc.at("s").at("key") == "");
}

TEST_CASE("throws on a line with no '='", "[ini]") {
    CHECK_THROWS_AS(parseIniString("[s]\nnotakeyvalue\n"), IniParseError);
}

TEST_CASE("throws on an unterminated section header", "[ini]") {
    CHECK_THROWS_AS(parseIniString("[unterminated\n"), IniParseError);
}

TEST_CASE("throws on an empty key", "[ini]") {
    CHECK_THROWS_AS(parseIniString("[s]\n = value\n"), IniParseError);
}

TEST_CASE("parseIniFile throws for a missing file", "[ini]") {
    CHECK_THROWS_AS(parseIniFile("/nonexistent/path/does-not-exist.ini"), IniParseError);
}
