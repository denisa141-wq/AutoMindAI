cmake_minimum_required(VERSION 3.20)
project(AutoMindAIHardwareSensorBridgeTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core)

add_library(hardware_sensor_worker_bridge
    ../../src/runtime/hardware_sensor_worker.cpp
    ../../src/runtime/hardware_sensor_worker.hpp
    ../../src/runtime/hardware_telemetry_aggregator.cpp
    ../../src/runtime/hardware_telemetry_aggregator.hpp
    ../../src/runtime/hardware_upgrade_advisor.cpp
    ../../src/runtime/hardware_upgrade_advisor.hpp
)
set_target_properties(hardware_sensor_worker_bridge PROPERTIES AUTOMOC ON)
target_include_directories(hardware_sensor_worker_bridge PUBLIC ../../src)
target_link_libraries(hardware_sensor_worker_bridge PUBLIC Qt6::Core)

if(MSVC)
    target_compile_options(hardware_sensor_worker_bridge PRIVATE /W4 /permissive-)
else()
    target_compile_options(hardware_sensor_worker_bridge PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(hardware_sensor_worker_bridge_tests ../hardware_sensor_worker_qt_test.cpp)
target_link_libraries(hardware_sensor_worker_bridge_tests PRIVATE hardware_sensor_worker_bridge Qt6::Core)

if(MSVC)
    target_compile_options(hardware_sensor_worker_bridge_tests PRIVATE /W4 /permissive- /UNDEBUG)
else()
    target_compile_options(hardware_sensor_worker_bridge_tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
endif()

enable_testing()
add_test(NAME hardware_sensor_worker_bridge_tests COMMAND hardware_sensor_worker_bridge_tests)

add_executable(hardware_telemetry_aggregator_bridge_tests ../hardware_telemetry_aggregator_qt_test.cpp)
target_link_libraries(hardware_telemetry_aggregator_bridge_tests PRIVATE hardware_sensor_worker_bridge Qt6::Core)
if(MSVC)
    target_compile_options(hardware_telemetry_aggregator_bridge_tests PRIVATE /W4 /permissive- /UNDEBUG)
else()
    target_compile_options(hardware_telemetry_aggregator_bridge_tests PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
endif()
add_test(NAME hardware_telemetry_aggregator_bridge_tests COMMAND hardware_telemetry_aggregator_bridge_tests)
