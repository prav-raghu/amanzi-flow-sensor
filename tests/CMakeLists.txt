include(CTest)

add_executable(amanzi_tests
    test_clock.cpp
    test_ini_parser.cpp
    test_config.cpp
    test_sustained_condition_tracker.cpp
    test_rolling_baseline.cpp
    test_leak_detector.cpp
    test_burst_detector.cpp
    test_reading_buffer.cpp
    test_tamper_monitor.cpp
    test_shipper.cpp
)
target_link_libraries(amanzi_tests PRIVATE amanzi_core Catch2::Catch2WithMain)
target_include_directories(amanzi_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# A single CTest entry running the whole Catch2 binary, rather than
# catch_discover_tests' one-test-per-case discovery: the latter runs the
# freshly built binary at build time to enumerate cases, which is brittle
# in sandboxed/offline build environments. `./tests/amanzi_tests` (or
# `ctest --test-dir build`) both run the full suite; use
# `./tests/amanzi_tests --list-tests` to see individual case names.
add_test(NAME amanzi_tests COMMAND amanzi_tests)
