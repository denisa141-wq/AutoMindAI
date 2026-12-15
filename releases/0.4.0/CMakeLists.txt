cmake_minimum_required(VERSION 3.20)
project(AutoMindAI VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(automindai_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(automind_core
    src/core/application.cpp
    src/core/config.cpp
    src/common/logger.cpp
    src/modules/module_registry.cpp
)
target_include_directories(automind_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(automind_core PRIVATE AUTOMINDAI_VERSION="${PROJECT_VERSION}")
automindai_enable_warnings(automind_core)

add_executable(automindai src/main.cpp)
target_link_libraries(automindai PRIVATE automind_core)
automindai_enable_warnings(automindai)

configure_file(config/default.ini config/default.ini COPYONLY)

include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE automind_core)
    automindai_enable_warnings(core_tests)
    add_test(NAME core_tests COMMAND core_tests)
endif()
