set(AMANZI_CORE_SOURCES
    util/Clock.cpp
    util/Logger.cpp
    config/IniParser.cpp
    config/Config.cpp
    buffer/Reading.cpp
    buffer/ReadingBuffer.cpp
    detection/LeakDetector.cpp
    detection/BurstDetector.cpp
    detection/DetectionEngine.cpp
    tamper/TamperMonitor.cpp
    mqtt/Topics.cpp
    mqtt/Shipper.cpp
    agent/Agent.cpp
)

if(AMANZI_HAVE_GPIOD)
    list(APPEND AMANZI_CORE_SOURCES sensor/GpiodPulseCounter.cpp tamper/GpiodGpioInput.cpp)
endif()

if(AMANZI_HAVE_MOSQUITTO)
    list(APPEND AMANZI_CORE_SOURCES mqtt/MosquittoMqttClient.cpp)
endif()

add_library(amanzi_core STATIC ${AMANZI_CORE_SOURCES})
target_include_directories(amanzi_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(amanzi_core PUBLIC SQLite::SQLite3 Threads::Threads)
target_compile_options(amanzi_core PRIVATE -Wall -Wextra)

if(AMANZI_HAVE_GPIOD)
    target_compile_definitions(amanzi_core PUBLIC AMANZI_ENABLE_GPIOD)
    target_link_libraries(amanzi_core PUBLIC PkgConfig::GPIOD)
endif()

if(AMANZI_HAVE_MOSQUITTO)
    target_compile_definitions(amanzi_core PUBLIC AMANZI_ENABLE_MOSQUITTO)
    target_link_libraries(amanzi_core PUBLIC PkgConfig::MOSQUITTO)
endif()

add_executable(amanzi_agent main.cpp)
target_link_libraries(amanzi_agent PRIVATE amanzi_core)
target_compile_options(amanzi_agent PRIVATE -Wall -Wextra)

install(TARGETS amanzi_agent RUNTIME DESTINATION bin)
