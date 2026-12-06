cmake_minimum_required(VERSION 3.20)
project(AutoMindAI VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(automind_core
    src/core/application.cpp
    src/core/config.cpp
    src/common/logger.cpp
    src/modules/module_registry.cpp
)
target_include_directories(automind_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(automind_core PRIVATE AUTOMINDAI_VERSION="${PROJECT_VERSION}")

add_executable(automindai src/main.cpp)
target_link_libraries(automindai PRIVATE automind_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE automind_core)
    add_test(NAME core_tests COMMAND core_tests)
endif()
