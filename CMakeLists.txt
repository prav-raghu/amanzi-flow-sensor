cmake_minimum_required(VERSION 3.16)
project(amanzi-flow-sensor
    VERSION 0.1.0
    DESCRIPTION "Water leak/burst detection agent for a mains-line flow sensor"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

option(AMANZI_ENABLE_MOSQUITTO "Build the real MQTT backend using libmosquitto" ON)
option(AMANZI_ENABLE_GPIOD "Build the real GPIO backends using libgpiod (pulse counter + tamper inputs)" ON)
option(AMANZI_BUILD_TESTS "Build the unit test suite (requires Catch2 3)" ON)

find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(PkgConfig QUIET)

# --- Optional: libmosquitto (real MQTT backend) -----------------------------
set(AMANZI_HAVE_MOSQUITTO FALSE)
if(AMANZI_ENABLE_MOSQUITTO AND PkgConfig_FOUND)
    pkg_check_modules(MOSQUITTO IMPORTED_TARGET libmosquitto)
    if(MOSQUITTO_FOUND)
        set(AMANZI_HAVE_MOSQUITTO TRUE)
    endif()
endif()
if(AMANZI_ENABLE_MOSQUITTO AND NOT AMANZI_HAVE_MOSQUITTO)
    message(WARNING "libmosquitto (pkg-config: libmosquitto) not found - building without the real "
                     "MQTT backend. Only NullMqttClient will be available; install libmosquitto-dev "
                     "(Debian/Ubuntu/Raspberry Pi OS) to enable it.")
endif()

# --- Optional: libgpiod (real GPIO backends) --------------------------------
set(AMANZI_HAVE_GPIOD FALSE)
if(AMANZI_ENABLE_GPIOD AND PkgConfig_FOUND)
    pkg_check_modules(GPIOD IMPORTED_TARGET libgpiod)
    if(GPIOD_FOUND)
        set(AMANZI_HAVE_GPIOD TRUE)
    endif()
endif()
if(AMANZI_ENABLE_GPIOD AND NOT AMANZI_HAVE_GPIOD)
    message(WARNING "libgpiod (pkg-config: libgpiod) not found - building without the real GPIO "
                     "backends. Only the simulated pulse counter / GPIO inputs will be available; "
                     "install libgpiod-dev (Debian/Ubuntu/Raspberry Pi OS) to enable them.")
endif()

add_subdirectory(src)

if(AMANZI_BUILD_TESTS)
    find_package(Catch2 3 QUIET)
    if(Catch2_FOUND)
        enable_testing()
        add_subdirectory(tests)
    else()
        message(WARNING "Catch2 3 not found - skipping the unit test suite. Install the 'catch2' "
                         "package (Debian/Ubuntu) or see https://github.com/catchorg/Catch2 to enable it.")
    endif()
endif()
