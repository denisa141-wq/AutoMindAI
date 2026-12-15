cmake_minimum_required(VERSION 3.20)
if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()
project(AutoMindAI VERSION 0.5.1 LANGUAGES CXX)

if(MSVC)
    # Avoid requiring a separately installed MSVC runtime on target machines.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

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
    src/plugins/dynamic_library.cpp
    src/plugins/plugin_loader.cpp
)
target_include_directories(automind_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(automind_core PRIVATE AUTOMINDAI_VERSION="${PROJECT_VERSION}")
target_link_libraries(automind_core PRIVATE ${CMAKE_DL_LIBS})
automindai_enable_warnings(automind_core)

add_executable(automindai src/main.cpp)
target_link_libraries(automindai PRIVATE automind_core)
target_compile_definitions(automindai PRIVATE AUTOMINDAI_VERSION="${PROJECT_VERSION}")
automindai_enable_warnings(automindai)

configure_file(config/default.ini config/default.ini COPYONLY)

include(CTest)
if(BUILD_TESTING)
    add_library(test_plugin MODULE tests/plugins/test_plugin.cpp)
    target_include_directories(test_plugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    set_target_properties(test_plugin PROPERTIES
        PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_plugins"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test_plugins"
    )
    automindai_enable_warnings(test_plugin)

    add_library(bad_test_plugin MODULE tests/plugins/bad_plugin.cpp)
    target_include_directories(bad_test_plugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    set_target_properties(bad_test_plugin PROPERTIES
        PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bad_test_plugins"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bad_test_plugins"
    )
    automindai_enable_warnings(bad_test_plugin)

    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE automind_core)
    target_compile_definitions(core_tests PRIVATE
        AUTOMINDAI_TEST_PLUGIN_PATH="$<TARGET_FILE:test_plugin>"
        AUTOMINDAI_BAD_TEST_PLUGIN_PATH="$<TARGET_FILE:bad_test_plugin>")
    add_dependencies(core_tests test_plugin bad_test_plugin)
    automindai_enable_warnings(core_tests)
    add_test(NAME core_tests COMMAND core_tests)
    add_test(NAME cli_help COMMAND automindai --help)
    add_test(NAME cli_version COMMAND automindai --version)
    set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "${PROJECT_VERSION}")
    add_test(NAME cli_config_check COMMAND automindai --check-config
        --config "${CMAKE_CURRENT_SOURCE_DIR}/config/default.ini")
    add_test(NAME cli_rejects_invalid_autoload COMMAND automindai --check-config
        --config "${CMAKE_CURRENT_SOURCE_DIR}/tests/config_invalid_autoload.ini")
    set_tests_properties(cli_rejects_invalid_autoload PROPERTIES WILL_FAIL TRUE)
endif()
