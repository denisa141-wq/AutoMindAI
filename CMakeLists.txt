cmake_minimum_required(VERSION 3.20)
# CMake 3.29+ changed how duplicate library dependencies are de-duplicated.
# Use the modern behavior when available while retaining the 3.20 baseline.
if(POLICY CMP0156)
    cmake_policy(SET CMP0156 NEW)
endif()
project(AutoMindAI VERSION 0.28.0 LANGUAGES CXX)

include(CTest)
option(AUTOMINDAI_BUILD_QT_TRAINING_TESTS "Build Qt TrainingOrchestrator contract tests" OFF)

# DevAgent is an independently supervised C++ service, not an in-process plugin.
# Keep it opt-in so Android and lightweight desktop builds do not acquire its
# SQLite/server dependencies unless the backend is explicitly requested.
option(AUTOMINDAI_BUILD_DEVAGENT "Build the standalone AutoMindAI DevAgent service" OFF)
if(AUTOMINDAI_BUILD_DEVAGENT)
    if(ANDROID)
        message(FATAL_ERROR "AutoMindAI DevAgent is a server/desktop service and is not built for Android.")
    endif()
    add_subdirectory(devagent)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

function(automindai_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

if(WIN32)
    add_library(automind_windows_hardware
        src/runtime/hardware_inventory_windows.cpp
        src/runtime/hardware_inventory_windows.hpp
        src/runtime/windows_device_inventory.cpp
        src/runtime/windows_device_inventory.hpp
    )
    target_include_directories(automind_windows_hardware PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(automind_windows_hardware PRIVATE dxgi advapi32 setupapi uuid)
    target_compile_definitions(automind_windows_hardware PRIVATE
        WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00 WINVER=0x0A00
    )
    automindai_enable_warnings(automind_windows_hardware)
endif()

add_library(automind_core
    src/installer/dependency_policy.cpp
    src/installer/install_transaction.cpp
    src/installer/install_executor.cpp
    src/installer/archive_path_policy.cpp
    src/installer/platform_detection.cpp
    src/runtime/hardware_profile.cpp
    src/runtime/avatar_quality_policy.cpp
    src/runtime/hardware_upgrade_advisor.cpp
    src/runtime/platform_hardware.cpp
    src/runtime/inference_advisor.cpp
    src/runtime/resource_governor.cpp
    src/runtime/resource_task_scheduler.cpp
    src/learning/learning_control.cpp
    src/learning/apsds_planner.cpp
    src/learning/goal_discovery.cpp
    src/learning/apsds_job_bridge.cpp
    src/learning/devagent_apsds_client.cpp
    src/learning/background_job_store.cpp
    src/learning/background_job_scheduler.cpp
    src/learning/background_job_service.cpp
    src/learning/training_gateway.cpp
    src/runtime/inference_backend_registry.cpp
    src/runtime/onnxruntime_directml_adapter.cpp
    src/backup/backup_manager.cpp
    src/backup/backup_rotation_journal.cpp
    src/backup/backup_rotation_coordinator.cpp
    src/backup/backup_key_store.cpp
    src/backup/backup_key_store_recovery.cpp
    src/backup/backup_key_migration.cpp
    src/backup/backup_change_watcher.cpp
    src/backup/platform_crypto.cpp
    src/security/avatar_profile_repository.cpp
    src/security/owner_account_store.cpp
    src/security/account_session_coordinator.cpp
    src/sync/sync_event.cpp
    src/sync/durable_sync_queue.cpp
    src/sync/device_gateway_protocol.cpp
    src/voice/voice_engine.cpp
    src/voice/voice_activity_detector.cpp
    src/voice/viseme_timeline.cpp
    src/avatar/avatar_controller.cpp
    src/avatar/glb_morph_adapter.cpp
    src/avatar/mhr_expression_adapter.cpp
    src/avatar/eye_gaze_controller.cpp
    src/anatomy/deformation_kernel.cpp
    src/anatomy/muscle_system.cpp
    src/anatomy/mhr_bone_name_binding.cpp
    src/anatomy/muscle_deformation_adapter.cpp
    src/anatomy/muscle_tendon_system.cpp
    src/core/application.cpp
    src/core/config.cpp
    src/core/assistant_profile.cpp
    src/ai/conversation_engine.cpp
    src/ai/conversation_mood_analyzer.cpp
    src/diagnostics/obd2.cpp
    src/diagnostics/isotp.cpp
    src/diagnostics/elm327.cpp
    src/diagnostics/serial_channel.cpp
    src/diagnostics/elm327_client.cpp
    src/common/logger.cpp
    src/modules/module_registry.cpp
    src/plugins/dynamic_library.cpp
    src/plugins/plugin_loader.cpp
)

# AutoMindAI AI modules 0.12.0 - 0.26.1
file(GLOB AUTOMINDAI_AI_MODULE_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ai/*.cpp"
)

list(REMOVE_ITEM AUTOMINDAI_AI_MODULE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ai/conversation_engine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ai/postgres_memory_repository.cpp"
)

target_sources(automind_core PRIVATE
    ${AUTOMINDAI_AI_MODULE_SOURCES}
)

target_include_directories(automind_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(automind_core PRIVATE AUTOMINDAI_VERSION="${PROJECT_VERSION}")
target_link_libraries(automind_core PRIVATE ${CMAKE_DL_LIBS} PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(automind_core PRIVATE dxgi bcrypt crypt32 advapi32)
else()
    find_package(OpenSSL 1.1.1 REQUIRED COMPONENTS Crypto)
    target_link_libraries(automind_core PRIVATE OpenSSL::Crypto)
endif()

# The libpq adapter is opt-in so portable and Android builds do not require libpq.
option(AUTOMINDAI_ENABLE_POSTGRES "Build the C++ PostgreSQL memory repository" OFF)
if(AUTOMINDAI_ENABLE_POSTGRES)
    find_package(PostgreSQL 14 REQUIRED)
    target_sources(automind_core PRIVATE src/ai/postgres_memory_repository.cpp)
    target_link_libraries(automind_core PUBLIC PostgreSQL::PostgreSQL)
    target_compile_definitions(automind_core PUBLIC AUTOMINDAI_HAS_POSTGRES=1)
endif()

# DirectML is opt-in: portable builds and CI do not require a local GPU SDK.
# Point AUTOMINDAI_ONNXRUNTIME_ROOT at an official ONNX Runtime package that
# includes the DirectML execution provider import library and headers.
option(AUTOMINDAI_ENABLE_ONNXRUNTIME_DIRECTML
    "Build the optional ONNX Runtime DirectML inference adapter" OFF)
set(AUTOMINDAI_ONNXRUNTIME_ROOT "" CACHE PATH
    "Root directory of the ONNX Runtime DirectML package")
if(AUTOMINDAI_ENABLE_ONNXRUNTIME_DIRECTML)
    if(NOT WIN32)
        message(FATAL_ERROR "The ONNX Runtime DirectML adapter is supported on Windows only")
    endif()

    find_path(AUTOMINDAI_ONNXRUNTIME_INCLUDE_DIR
        NAMES onnxruntime_cxx_api.h
        HINTS "${AUTOMINDAI_ONNXRUNTIME_ROOT}" "$ENV{ONNXRUNTIME_ROOT}"
        PATH_SUFFIXES include)
    find_path(AUTOMINDAI_ONNXRUNTIME_DML_INCLUDE_DIR
        NAMES dml_provider_factory.h
        HINTS "${AUTOMINDAI_ONNXRUNTIME_ROOT}" "$ENV{ONNXRUNTIME_ROOT}"
        PATH_SUFFIXES include)
    find_library(AUTOMINDAI_ONNXRUNTIME_LIBRARY
        NAMES onnxruntime
        HINTS "${AUTOMINDAI_ONNXRUNTIME_ROOT}" "$ENV{ONNXRUNTIME_ROOT}"
        PATH_SUFFIXES lib)
    find_library(AUTOMINDAI_ONNXRUNTIME_DML_LIBRARY
        NAMES onnxruntime_providers_dml
        HINTS "${AUTOMINDAI_ONNXRUNTIME_ROOT}" "$ENV{ONNXRUNTIME_ROOT}"
        PATH_SUFFIXES lib)

    if(NOT AUTOMINDAI_ONNXRUNTIME_INCLUDE_DIR OR
       NOT AUTOMINDAI_ONNXRUNTIME_DML_INCLUDE_DIR OR
       NOT AUTOMINDAI_ONNXRUNTIME_LIBRARY OR
       NOT AUTOMINDAI_ONNXRUNTIME_DML_LIBRARY)
        message(FATAL_ERROR
            "DirectML enabled, but ONNX Runtime/DirectML headers, onnxruntime.lib, or "
            "onnxruntime_providers_dml.lib were not found. Set AUTOMINDAI_ONNXRUNTIME_ROOT.")
    endif()

    target_include_directories(automind_core PRIVATE
        "${AUTOMINDAI_ONNXRUNTIME_INCLUDE_DIR}"
        "${AUTOMINDAI_ONNXRUNTIME_DML_INCLUDE_DIR}")
    target_link_libraries(automind_core PRIVATE
        "${AUTOMINDAI_ONNXRUNTIME_LIBRARY}"
        "${AUTOMINDAI_ONNXRUNTIME_DML_LIBRARY}")
    target_compile_definitions(automind_core PRIVATE
        AUTOMINDAI_HAS_ONNXRUNTIME_DIRECTML=1)
endif()
automindai_enable_warnings(automind_core)

add_executable(automindai src/main.cpp)
target_link_libraries(automindai PRIVATE automind_core)
target_compile_definitions(automindai PRIVATE AUTOMINDAI_VERSION="${PROJECT_VERSION}")
if(MINGW)
    # Ship a self-contained executable: do not require MinGW runtime DLLs
    # (libstdc++-6, libgcc_s_seh-1, libwinpthread-1) on the target machine.
    target_link_options(automindai PRIVATE -static -static-libgcc -static-libstdc++)
endif()
automindai_enable_warnings(automindai)

if(BUILD_TESTING)
add_executable(install_executor_tests tests/install_executor_tests.cpp)
target_link_libraries(install_executor_tests PRIVATE automind_core)
automindai_enable_warnings(install_executor_tests)
if(MSVC)
    target_compile_options(install_executor_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(install_executor_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME install_executor_tests COMMAND install_executor_tests)

add_executable(eye_gaze_controller_tests tests/eye_gaze_controller_tests.cpp)
target_link_libraries(eye_gaze_controller_tests PRIVATE automind_core)
automindai_enable_warnings(eye_gaze_controller_tests)
# Keep assert-based controller checks active in Release CI builds.
if(MSVC)
    target_compile_options(eye_gaze_controller_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(eye_gaze_controller_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME eye_gaze_controller_tests COMMAND eye_gaze_controller_tests)

add_executable(avatar_quality_policy_tests tests/avatar_quality_policy_tests.cpp)
target_link_libraries(avatar_quality_policy_tests PRIVATE automind_core)
automindai_enable_warnings(avatar_quality_policy_tests)
if(MSVC)
    target_compile_options(avatar_quality_policy_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(avatar_quality_policy_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME avatar_quality_policy_tests COMMAND avatar_quality_policy_tests)

add_executable(mhr_expression_adapter_tests tests/mhr_expression_adapter_tests.cpp)
target_link_libraries(mhr_expression_adapter_tests PRIVATE automind_core)
automindai_enable_warnings(mhr_expression_adapter_tests)
if(MSVC)
    target_compile_options(mhr_expression_adapter_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(mhr_expression_adapter_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME mhr_expression_adapter_tests COMMAND mhr_expression_adapter_tests)

add_executable(muscle_system_tests tests/muscle_system_tests.cpp)
target_link_libraries(muscle_system_tests PRIVATE automind_core)
automindai_enable_warnings(muscle_system_tests)
if(MSVC)
    target_compile_options(muscle_system_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(muscle_system_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME muscle_system_tests COMMAND muscle_system_tests)

add_executable(muscle_deformation_integration_tests tests/muscle_deformation_integration_tests.cpp)
target_link_libraries(muscle_deformation_integration_tests PRIVATE automind_core)
automindai_enable_warnings(muscle_deformation_integration_tests)
if(MSVC)
    target_compile_options(muscle_deformation_integration_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(muscle_deformation_integration_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME muscle_deformation_integration_tests COMMAND muscle_deformation_integration_tests)

add_executable(muscle_tendon_system_tests tests/muscle_tendon_system_tests.cpp)
target_link_libraries(muscle_tendon_system_tests PRIVATE automind_core)
automindai_enable_warnings(muscle_tendon_system_tests)
if(MSVC)
    target_compile_options(muscle_tendon_system_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(muscle_tendon_system_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME muscle_tendon_system_tests COMMAND muscle_tendon_system_tests)
add_executable(conversation_mood_analyzer_tests tests/conversation_mood_analyzer_tests.cpp)
target_link_libraries(conversation_mood_analyzer_tests PRIVATE automind_core)
automindai_enable_warnings(conversation_mood_analyzer_tests)
if(MSVC)
    target_compile_options(conversation_mood_analyzer_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(conversation_mood_analyzer_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME conversation_mood_analyzer_tests COMMAND conversation_mood_analyzer_tests)

add_executable(durable_sync_queue_tests tests/durable_sync_queue_tests.cpp)
target_link_libraries(durable_sync_queue_tests PRIVATE automind_core)
automindai_enable_warnings(durable_sync_queue_tests)
if(MSVC)
    target_compile_options(durable_sync_queue_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(durable_sync_queue_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME durable_sync_queue_tests COMMAND durable_sync_queue_tests)

add_executable(device_gateway_protocol_tests tests/device_gateway_protocol_tests.cpp)
target_link_libraries(device_gateway_protocol_tests PRIVATE automind_core)
automindai_enable_warnings(device_gateway_protocol_tests)
if(MSVC)
    target_compile_options(device_gateway_protocol_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(device_gateway_protocol_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME device_gateway_protocol_tests COMMAND device_gateway_protocol_tests)

add_executable(hybrid_model_provider_tests tests/hybrid_model_provider_tests.cpp)
target_link_libraries(hybrid_model_provider_tests PRIVATE automind_core)
automindai_enable_warnings(hybrid_model_provider_tests)
if(MSVC)
    target_compile_options(hybrid_model_provider_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(hybrid_model_provider_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME hybrid_model_provider_tests COMMAND hybrid_model_provider_tests)

add_executable(resource_governor_tests tests/resource_governor_tests.cpp)
target_link_libraries(resource_governor_tests PRIVATE automind_core)
automindai_enable_warnings(resource_governor_tests)
if(MSVC)
    target_compile_options(resource_governor_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(resource_governor_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME resource_governor_tests COMMAND resource_governor_tests)

add_executable(platform_detection_tests tests/platform_detection_tests.cpp)
target_link_libraries(platform_detection_tests PRIVATE automind_core)
automindai_enable_warnings(platform_detection_tests)
if(MSVC)
    target_compile_options(platform_detection_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(platform_detection_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME platform_detection_tests COMMAND platform_detection_tests)

add_executable(install_transaction_tests tests/install_transaction_tests.cpp)
target_link_libraries(install_transaction_tests PRIVATE automind_core)
automindai_enable_warnings(install_transaction_tests)
if(MSVC)
    target_compile_options(install_transaction_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(install_transaction_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME install_transaction_tests COMMAND install_transaction_tests)

add_executable(archive_path_policy_tests tests/archive_path_policy_tests.cpp)
target_link_libraries(archive_path_policy_tests PRIVATE automind_core)
automindai_enable_warnings(archive_path_policy_tests)
if(MSVC)
    target_compile_options(archive_path_policy_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(archive_path_policy_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME archive_path_policy_tests COMMAND archive_path_policy_tests)

add_executable(dependency_policy_tests tests/dependency_policy_tests.cpp)
target_link_libraries(dependency_policy_tests PRIVATE automind_core)
automindai_enable_warnings(dependency_policy_tests)
if(MSVC)
    target_compile_options(dependency_policy_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(dependency_policy_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME dependency_policy_tests COMMAND dependency_policy_tests)

add_executable(platform_hardware_tests tests/platform_hardware_tests.cpp)
target_link_libraries(platform_hardware_tests PRIVATE automind_core)
automindai_enable_warnings(platform_hardware_tests)
if(MSVC)
    target_compile_options(platform_hardware_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(platform_hardware_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME platform_hardware_tests COMMAND platform_hardware_tests)

add_executable(apsds_planner_tests tests/apsds_planner_tests.cpp)
target_link_libraries(apsds_planner_tests PRIVATE automind_core)
automindai_enable_warnings(apsds_planner_tests)
if(MSVC)
    target_compile_options(apsds_planner_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(apsds_planner_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME apsds_planner_tests COMMAND apsds_planner_tests)

add_executable(goal_discovery_tests tests/goal_discovery_tests.cpp)
target_link_libraries(goal_discovery_tests PRIVATE automind_core)
automindai_enable_warnings(goal_discovery_tests)
if(MSVC)
    target_compile_options(goal_discovery_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(goal_discovery_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME goal_discovery_tests COMMAND goal_discovery_tests)

add_executable(apsds_job_bridge_tests tests/apsds_job_bridge_tests.cpp)
target_link_libraries(apsds_job_bridge_tests PRIVATE automind_core)
automindai_enable_warnings(apsds_job_bridge_tests)
if(MSVC)
    target_compile_options(apsds_job_bridge_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(apsds_job_bridge_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME apsds_job_bridge_tests COMMAND apsds_job_bridge_tests)

add_executable(devagent_apsds_client_tests tests/devagent_apsds_client_tests.cpp)
target_link_libraries(devagent_apsds_client_tests PRIVATE automind_core)
automindai_enable_warnings(devagent_apsds_client_tests)
if(MSVC)
    target_compile_options(devagent_apsds_client_tests PRIVATE /UNDEBUG)
else()
    target_compile_options(devagent_apsds_client_tests PRIVATE -UNDEBUG)
endif()
add_test(NAME devagent_apsds_client_tests COMMAND devagent_apsds_client_tests)
endif()
add_custom_command(TARGET automindai POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:automindai>/config"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/config/default.ini"
        "$<TARGET_FILE_DIR:automindai>/config/default.ini")

# The desktop UI is optional so the portable core and its tests remain buildable
# on systems where Qt 6 is not installed.
find_package(Qt6 6.2 QUIET COMPONENTS Core Gui Widgets Qml Quick QuickControls2)
set(AUTOMINDAI_QT_GUI_FOUND ${Qt6_FOUND})
find_package(Qt6 6.2 QUIET COMPONENTS Network)
find_package(Qt6 6.2 QUIET COMPONENTS WebSockets)
find_package(Qt6 6.2 QUIET COMPONENTS Quick3D)
find_package(Qt6 6.2 QUIET COMPONENTS Quick3DAssetUtils)
find_package(Qt6 6.2 QUIET COMPONENTS Multimedia)

# The sensor worker is optional at configure time. When the .NET 10 SDK is
# present, publish the self-contained Windows worker beside the desktop app.
if(WIN32)
    find_program(AUTOMINDAI_DOTNET_EXECUTABLE NAMES dotnet dotnet.exe)
    if(AUTOMINDAI_DOTNET_EXECUTABLE)
        execute_process(
            COMMAND ${AUTOMINDAI_DOTNET_EXECUTABLE} --version
            OUTPUT_VARIABLE AUTOMINDAI_DOTNET_SDK_VERSION
            RESULT_VARIABLE AUTOMINDAI_DOTNET_VERSION_RESULT
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
    endif()
    if(AUTOMINDAI_DOTNET_EXECUTABLE AND
       AUTOMINDAI_DOTNET_VERSION_RESULT EQUAL 0 AND
       AUTOMINDAI_DOTNET_SDK_VERSION VERSION_GREATER_EQUAL "10.0")
        set(AUTOMINDAI_HARDWARE_WORKER_OUTPUT
            "${CMAKE_CURRENT_BINARY_DIR}/hardware_sensor_worker")
        add_custom_target(automindai_hardware_sensor_worker
            COMMAND ${AUTOMINDAI_DOTNET_EXECUTABLE} publish
                "${CMAKE_CURRENT_SOURCE_DIR}/tools/hardware_sensor_worker/HardwareSensorWorker.csproj"
                --configuration $<CONFIG>
                --runtime win-x64
                --self-contained true
                --output "${AUTOMINDAI_HARDWARE_WORKER_OUTPUT}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/third_party/LibreHardwareMonitor/README.md"
                "${AUTOMINDAI_HARDWARE_WORKER_OUTPUT}/THIRD_PARTY_NOTICES.md"
            BYPRODUCTS
                "${AUTOMINDAI_HARDWARE_WORKER_OUTPUT}/AutoMindAI.HardwareSensorWorker.exe"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/tools/hardware_sensor_worker/HardwareSensorWorker.csproj"
                "${CMAKE_CURRENT_SOURCE_DIR}/tools/hardware_sensor_worker/Program.cs"
            VERBATIM
            COMMENT "Publishing optional AutoMindAI hardware sensor worker"
        )
    else()
        message(STATUS ".NET 10+ SDK not found: hardware sensor worker publish is disabled")
    endif()
endif()

# Optional LibreHardwareMonitor process bridge. The portable core remains
# independent of Qt; only the Qt-enabled desktop build supervises the worker.
if(TARGET Qt6::Core)
    add_library(automind_qt_hardware
        src/runtime/hardware_sensor_worker.cpp
        src/runtime/hardware_sensor_worker.hpp
        src/runtime/hardware_telemetry_aggregator.cpp
        src/runtime/hardware_telemetry_aggregator.hpp
    )
    set_target_properties(automind_qt_hardware PROPERTIES AUTOMOC ON)
    target_include_directories(automind_qt_hardware PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(automind_qt_hardware PUBLIC automind_core Qt6::Core)
    automindai_enable_warnings(automind_qt_hardware)
endif()

# The built-in rigged avatar is generated offline by Qt's Balsam importer.
# RuntimeLoader remains available for user-selected, unrigged GLB previews.
find_package(Python3 QUIET COMPONENTS Interpreter)
find_program(AUTOMINDAI_BALSAM_EXECUTABLE NAMES balsam balsam.exe
    HINTS "$ENV{QT_ROOT_DIR}/bin" "${Qt6_DIR}/../../../bin")
find_program(AUTOMINDAI_BLENDER_EXECUTABLE NAMES blender blender.exe)
option(AUTOMINDAI_REQUIRE_BALSAM "Fail configuration when the rigged avatar toolchain is unavailable" OFF)
if(AUTOMINDAI_REQUIRE_BALSAM AND (NOT AUTOMINDAI_BALSAM_EXECUTABLE OR NOT AUTOMINDAI_BLENDER_EXECUTABLE))
    message(FATAL_ERROR "Blender 4.2+ and Qt Balsam are required for this build")
endif()

# Keep the HTTPS adapter as an optional Qt-backed library. The AI provider
# interface and its tests remain usable without Qt or a network stack.
if(TARGET Qt6::Core)
    add_library(automind_qt_voice
        src/voice/canora_voice_engine.cpp
        src/voice/canora_voice_engine.hpp
        src/voice/qwen3_tts_voice_engine.cpp
        src/voice/qwen3_tts_voice_engine.hpp
        src/voice/piper_voice_engine.cpp
        src/voice/piper_voice_engine.hpp
    )
    target_include_directories(automind_qt_voice PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(automind_qt_voice PUBLIC automind_core Qt6::Core)
    automindai_enable_warnings(automind_qt_voice)
endif()

if(Qt6Network_FOUND)
    add_library(automind_qt_transport src/ai/qt_http_transport.cc)
    target_include_directories(automind_qt_transport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(automind_qt_transport PUBLIC automind_core Qt6::Core Qt6::Network)
    automindai_enable_warnings(automind_qt_transport)
endif()

# Isolated Python training service adapter. Build only when all required Qt SDK targets exist.
# Headless core builds must not acquire a Qt dependency.
if(AUTOMINDAI_QT_GUI_FOUND AND Qt6Network_FOUND AND
   TARGET Qt6::Core AND TARGET Qt6::Network AND TARGET Qt6::Gui AND
   TARGET Qt6::Widgets AND TARGET Qt6::Qml AND TARGET Qt6::Quick AND
   TARGET Qt6::QuickControls2)
    add_library(automind_qt_training
        src/learning/training_orchestrator.cpp
        src/learning/training_orchestrator.hpp
    )
    set_target_properties(automind_qt_training PROPERTIES AUTOMOC ON)
    target_include_directories(automind_qt_training PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(automind_qt_training PUBLIC automind_core Qt6::Core Qt6::Network)
    automindai_enable_warnings(automind_qt_training)
endif()

if(AUTOMINDAI_QT_GUI_FOUND AND Qt6Network_FOUND)
    set(CMAKE_AUTOMOC ON)
    set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
    set_source_files_properties(qml/AutoMindTheme.qml PROPERTIES
        QT_RESOURCE_ALIAS AutoMindTheme.qml
        QT_QML_SINGLETON_TYPE TRUE)
    set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait.jpg PROPERTIES QT_RESOURCE_ALIAS assistant_portrait.jpg)
    set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait_speaking.jpg PROPERTIES QT_RESOURCE_ALIAS assistant_portrait_speaking.jpg)
    set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait_tech.gif PROPERTIES QT_RESOURCE_ALIAS assistant_portrait_tech.gif)
    set(AUTOMINDAI_QML_FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/qml/Main.qml
        ${CMAKE_CURRENT_SOURCE_DIR}/qml/AutoMindTheme.qml)
    set(AUTOMINDAI_AVATAR_RESOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait.jpg
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait_speaking.jpg
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait_tech.gif)
    set(AUTOMINDAI_AVATAR_20_FRAME_AVAILABLE OFF)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait_speaking_20.png")
        set_source_files_properties(
            ${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait_speaking_20.png
            PROPERTIES QT_RESOURCE_ALIAS assistant_portrait_speaking_20.png)
        list(APPEND AUTOMINDAI_AVATAR_RESOURCES
            ${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait_speaking_20.png)
        set(AUTOMINDAI_AVATAR_20_FRAME_AVAILABLE ON)
    endif()
    if(TARGET Qt6::Quick3D AND TARGET Qt6::Quick3DAssetUtils)
        set_source_files_properties(qml/Avatar3D.qml PROPERTIES QT_RESOURCE_ALIAS Avatar3D.qml)
        list(APPEND AUTOMINDAI_QML_FILES ${CMAKE_CURRENT_SOURCE_DIR}/qml/Avatar3D.qml)
    endif()
    qt_add_executable(automindai_gui
        src/gui/main.cpp
        src/gui/profile_controller.cpp
        src/gui/profile_controller.hpp
        src/gui/backup_controller.cpp
        src/gui/backup_controller.hpp
        src/gui/artifact_registry_controller.cpp
        src/gui/artifact_registry_controller.hpp
        src/gui/folder_dialog_adapter.cpp
        src/gui/folder_dialog_adapter.hpp
        src/gui/learning_controller.cpp
        src/gui/learning_controller.hpp
        src/gui/avatar_presentation_bridge.cpp
        src/gui/avatar_presentation_bridge.hpp
        src/gui/chat_controller.cpp
        src/gui/chat_controller.hpp
        src/gui/devagent_control_client.cpp
        src/gui/devagent_control_client.hpp
        src/gui/tray_controller.cpp
        src/gui/tray_controller.hpp
        src/companion/companion_protocol.cpp
        src/companion/companion_protocol.hpp
    )
    if(Qt6WebSockets_FOUND)
        target_sources(automindai_gui PRIVATE
            src/companion/companion_server.cpp
            src/companion/companion_server.hpp
            src/companion/companion_process_manager.cpp
            src/companion/companion_process_manager.hpp
        )
        target_link_libraries(automindai_gui PRIVATE Qt6::WebSockets)
        target_compile_definitions(automindai_gui PRIVATE AUTOMINDAI_HAS_COMPANION_WEBSOCKETS=1)
    else()
        message(STATUS "Qt WebSockets not found: UE5 companion integration is disabled")
    endif()
    # The former procedural avatar generator used the retired 66-bone rig.
    # Do not generate or package that rig. The Qt companion uses its built-in
    # non-rigged presentation until the canonical MHR-126 asset is wired into
    # this pipeline; UE5.6 remains the native MHR runtime path.
    if(AUTOMINDAI_REQUIRE_BALSAM)
        message(FATAL_ERROR
            "The legacy procedural avatar pipeline has been retired. "
            "A Qt MHR-126 asset pipeline is not yet configured; "
            "disable AUTOMINDAI_REQUIRE_BALSAM or use the UE5.6 MHR runtime.")
    else()
        message(STATUS
            "Legacy procedural avatar generation is disabled; "
            "using the built-in Qt avatar presentation until MHR-126 Qt import is available.")
    endif()

    qt_add_qml_module(automindai_gui
        URI AutoMindAI
        VERSION 1.0
        RESOURCE_PREFIX /qt/qml
        QML_FILES ${AUTOMINDAI_QML_FILES}
        RESOURCES ${AUTOMINDAI_AVATAR_RESOURCES}
    )
    target_include_directories(automindai_gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/gui)
    if(WIN32)
        target_link_libraries(automindai_gui PRIVATE automind_windows_hardware)
        target_compile_definitions(automindai_gui PRIVATE AUTOMINDAI_HAS_WINDOWS_HARDWARE_INVENTORY=1)
    endif()
    target_link_libraries(automindai_gui PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2
        Qt6::Network automind_qt_transport automind_qt_training automind_qt_voice automind_qt_hardware
    )

    if(Qt6Multimedia_FOUND)
        target_sources(automindai_gui PRIVATE
            src/gui/voice_playback_controller.cpp
            src/gui/voice_playback_controller.hpp
            src/gui/speech_recognition_controller.cpp
            src/gui/speech_recognition_controller.hpp
        )
        target_link_libraries(automindai_gui PRIVATE Qt6::Multimedia)
        target_compile_definitions(automindai_gui PRIVATE AUTOMINDAI_HAS_QT_MULTIMEDIA=1)
    else()
        message(STATUS "Qt Multimedia not found: Canora synthesis adapter is available, audio playback is disabled")
    endif()
    if(TARGET Qt6::Quick3D)
        target_link_libraries(automindai_gui PRIVATE Qt6::Quick3D)
        target_compile_definitions(automindai_gui PRIVATE AUTOMINDAI_HAS_QUICK3D=1)
    endif()
    if(TARGET Qt6::Quick3DAssetUtils)
        target_link_libraries(automindai_gui PRIVATE Qt6::Quick3DAssetUtils)
        target_compile_definitions(automindai_gui PRIVATE AUTOMINDAI_HAS_QUICK3D_ASSETUTILS=1)
    endif()
    if(AUTOMINDAI_AVATAR_20_FRAME_AVAILABLE)
        target_compile_definitions(automindai_gui PRIVATE AUTOMINDAI_HAS_AVATAR_20_FRAME=1)
    endif()
    automindai_enable_warnings(automindai_gui)
    add_custom_command(TARGET automindai_gui POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:automindai_gui>/config"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/config/default.ini"
            "$<TARGET_FILE_DIR:automindai_gui>/config/default.ini"
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:automindai_gui>/tools"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/canora_worker.py"
            "$<TARGET_FILE_DIR:automindai_gui>/tools/canora_worker.py"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/qwen3_tts_worker.py"
            "$<TARGET_FILE_DIR:automindai_gui>/tools/qwen3_tts_worker.py"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/whisper_stt_worker.py"
            "$<TARGET_FILE_DIR:automindai_gui>/tools/whisper_stt_worker.py")

    # Register the actual desktop executable in the same per-user registry used
    # by the Qt menu and Android Gradle adapter. A compiler success is pending,
    # never automatically promoted to the current release.
    if(Python3_Interpreter_FOUND)
        if(WIN32)
            set(AUTOMINDAI_ARTIFACT_PLATFORM "windows")
            if(DEFINED ENV{APPDATA} AND NOT "$ENV{APPDATA}" STREQUAL "")
                set(_automindai_registry_base "$ENV{APPDATA}")
            else()
                set(_automindai_registry_base "$ENV{USERPROFILE}/AppData/Roaming")
            endif()
            set(_automindai_registry_default "${_automindai_registry_base}/AutoMindAI/build-artifacts")
        elseif(APPLE)
            set(AUTOMINDAI_ARTIFACT_PLATFORM "macos")
            set(_automindai_registry_default "$ENV{HOME}/Library/Application Support/AutoMindAI/build-artifacts")
        else()
            set(AUTOMINDAI_ARTIFACT_PLATFORM "linux")
            if(DEFINED ENV{XDG_DATA_HOME} AND NOT "$ENV{XDG_DATA_HOME}" STREQUAL "")
                set(_automindai_registry_base "$ENV{XDG_DATA_HOME}")
            else()
                set(_automindai_registry_base "$ENV{HOME}/.local/share")
            endif()
            set(_automindai_registry_default "${_automindai_registry_base}/automindai/build-artifacts")
        endif()
        set(AUTOMINDAI_ARTIFACT_REGISTRY_DIR "" CACHE PATH
            "Shared AutoMindAI artifact registry directory")
        if(DEFINED ENV{AUTOMINDAI_ARTIFACT_REGISTRY_DIR} AND
           NOT "$ENV{AUTOMINDAI_ARTIFACT_REGISTRY_DIR}" STREQUAL "")
            set(AUTOMINDAI_ARTIFACT_REGISTRY_DIR "$ENV{AUTOMINDAI_ARTIFACT_REGISTRY_DIR}" CACHE PATH
                "Shared AutoMindAI artifact registry directory" FORCE)
        elseif(NOT AUTOMINDAI_ARTIFACT_REGISTRY_DIR)
            set(AUTOMINDAI_ARTIFACT_REGISTRY_DIR "${_automindai_registry_default}" CACHE PATH
                "Shared AutoMindAI artifact registry directory" FORCE)
        endif()
        if(DEFINED ENV{AUTOMINDAI_SOURCE_REVISION} AND NOT "$ENV{AUTOMINDAI_SOURCE_REVISION}" STREQUAL "")
            set(_automindai_source_revision "$ENV{AUTOMINDAI_SOURCE_REVISION}")
        else()
            set(_automindai_source_revision "workspace")
        endif()
        # A build ticket is reserved immediately before linking, then passed to
        # both pending registration and the explicit CTest publication gate.
        # Distinct channels keep platform executable releases independent.
        set(_automindai_artifact_ticket "${CMAKE_CURRENT_BINARY_DIR}/automindai-artifact-ticket-$<CONFIG>.json")
        add_custom_command(TARGET automindai_gui PRE_LINK
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/artifact_registry.py"
                --registry-dir "${AUTOMINDAI_ARTIFACT_REGISTRY_DIR}" --best-effort begin-build
                --platform "${AUTOMINDAI_ARTIFACT_PLATFORM}"
                --version "${PROJECT_VERSION}"
                --channel desktop
                --source-revision "${_automindai_source_revision}"
                --ticket-file "${_automindai_artifact_ticket}"
            VERBATIM
            COMMENT "Reserving a desktop build generation in the AutoMindAI artifact registry")
        add_custom_command(TARGET automindai_gui POST_BUILD
            COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/artifact_registry.py"
                --registry-dir "${AUTOMINDAI_ARTIFACT_REGISTRY_DIR}" --best-effort register
                --file "$<TARGET_FILE:automindai_gui>"
                --platform "${AUTOMINDAI_ARTIFACT_PLATFORM}"
                --version "${PROJECT_VERSION}"
                --channel desktop
                --build-id-file "${_automindai_artifact_ticket}"
                --source-revision "${_automindai_source_revision}"
                --validation pending
            VERBATIM
            COMMENT "Registering the newly linked desktop executable as a pending artifact")
        if(BUILD_TESTING)
            add_custom_target(verifyAndPublishDesktopArtifact
                COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/artifact_registry.py"
                    --registry-dir "${AUTOMINDAI_ARTIFACT_REGISTRY_DIR}" --best-effort begin-build
                    --platform "${AUTOMINDAI_ARTIFACT_PLATFORM}"
                    --version "${PROJECT_VERSION}"
                    --channel desktop
                    --source-revision "${_automindai_source_revision}"
                    --ticket-file "${_automindai_artifact_ticket}"
                COMMAND ${CMAKE_CTEST_COMMAND} --test-dir "${CMAKE_BINARY_DIR}" --output-on-failure
                COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/artifact_registry.py"
                    --registry-dir "${AUTOMINDAI_ARTIFACT_REGISTRY_DIR}" --best-effort register
                    --file "$<TARGET_FILE:automindai_gui>"
                    --platform "${AUTOMINDAI_ARTIFACT_PLATFORM}"
                    --version "${PROJECT_VERSION}"
                    --channel desktop
                    --build-id-file "${_automindai_artifact_ticket}"
                    --source-revision "${_automindai_source_revision}"
                    --validation passed
                DEPENDS automindai_gui
                VERBATIM
                COMMENT "Running CTest and publishing only the latest desktop build when all tests pass")
        endif()
    else()
        message(STATUS "Python3 not found: desktop artifact registration is disabled")
    endif()

    if(TARGET automindai_hardware_sensor_worker)
        add_dependencies(automindai_gui automindai_hardware_sensor_worker)
        add_custom_command(TARGET automindai_gui POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${AUTOMINDAI_HARDWARE_WORKER_OUTPUT}"
                "$<TARGET_FILE_DIR:automindai_gui>/hardware_sensor_worker"
            COMMENT "Copying the self-contained hardware sensor worker"
        )
    endif()
else()
    message(STATUS "Qt 6.2+ with Qt Network not found: desktop GUI target is disabled; core/CLI remain available")
endif()

# Optional ONNX Runtime GenAI C++ provider. Keep the default build independent
# from the preview SDK; users opt in with an explicit SDK root.
option(AUTOMINDAI_ENABLE_ONNXRUNTIME_GENAI
    "Enable the optional ONNX Runtime GenAI local chat provider" OFF)
set(AUTOMINDAI_ONNXRUNTIME_GENAI_ROOT "$ENV{ONNXRUNTIME_GENAI_ROOT}"
    CACHE PATH "ONNX Runtime GenAI SDK installation root")
if(AUTOMINDAI_ENABLE_ONNXRUNTIME_GENAI)
    find_path(AUTOMINDAI_ONNXRUNTIME_GENAI_INCLUDE_DIR
        NAMES ort_genai.h
        HINTS "${AUTOMINDAI_ONNXRUNTIME_GENAI_ROOT}"
        PATH_SUFFIXES include)
    find_library(AUTOMINDAI_ONNXRUNTIME_GENAI_LIBRARY
        NAMES onnxruntime-genai onnxruntime_genai
        HINTS "${AUTOMINDAI_ONNXRUNTIME_GENAI_ROOT}"
        PATH_SUFFIXES lib lib/x64)
    if(NOT AUTOMINDAI_ONNXRUNTIME_GENAI_INCLUDE_DIR OR
       NOT AUTOMINDAI_ONNXRUNTIME_GENAI_LIBRARY)
        message(FATAL_ERROR
            "ONNX Runtime GenAI SDK not found. Set ONNXRUNTIME_GENAI_ROOT "
            "to a package containing include/ort_genai.h and its import library.")
    endif()
    target_include_directories(automind_core PRIVATE
        "${AUTOMINDAI_ONNXRUNTIME_GENAI_INCLUDE_DIR}")
    target_link_libraries(automind_core PRIVATE
        "${AUTOMINDAI_ONNXRUNTIME_GENAI_LIBRARY}")
    target_compile_definitions(automind_core PRIVATE
        AUTOMINDAI_HAS_ONNXRUNTIME_GENAI=1)
    message(STATUS "ONNX Runtime GenAI provider enabled")
else()
    message(STATUS "ONNX Runtime GenAI provider disabled (optional SDK not requested)")
endif()

if(BUILD_TESTING)

    # Backup security and recovery tests were present in the repository but were
    # not registered with CTest. Keep them in every portable core CI build.
    foreach(backup_test IN ITEMS
        backup_manager_tests
        backup_rotation_journal_tests
        backup_rotation_coordinator_tests
        backup_key_store_tests
        backup_key_migration_tests
        backup_change_watcher_tests
        platform_crypto_tests
    )
        add_executable(${backup_test} tests/${backup_test}.cpp)
        target_link_libraries(${backup_test} PRIVATE automind_core)
        automindai_enable_warnings(${backup_test})
        if(MSVC)
            target_compile_options(${backup_test} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${backup_test} PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${backup_test} COMMAND ${backup_test})
    endforeach()

    add_executable(anthropic_provider_tests
        tests/anthropic_provider_tests.cpp)
    target_link_libraries(anthropic_provider_tests PRIVATE automind_core)
    automindai_enable_warnings(anthropic_provider_tests)
    if(MSVC)
        target_compile_options(anthropic_provider_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(anthropic_provider_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME anthropic_provider_tests COMMAND anthropic_provider_tests)

    add_executable(onnxruntime_genai_provider_tests
        tests/onnxruntime_genai_provider_tests.cpp)
    target_link_libraries(onnxruntime_genai_provider_tests PRIVATE automind_core)
    automindai_enable_warnings(onnxruntime_genai_provider_tests)
    if(MSVC)
        target_compile_options(onnxruntime_genai_provider_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(onnxruntime_genai_provider_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME onnxruntime_genai_provider_tests
        COMMAND onnxruntime_genai_provider_tests)

    add_executable(local_model_catalog_tests
        tests/local_model_catalog_tests.cpp)
    target_link_libraries(local_model_catalog_tests PRIVATE automind_core)
    automindai_enable_warnings(local_model_catalog_tests)
    if(MSVC)
        target_compile_options(local_model_catalog_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(local_model_catalog_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME local_model_catalog_tests COMMAND local_model_catalog_tests)

    add_executable(inference_advisor_tests
        tests/inference_advisor_tests.cpp)
    target_link_libraries(inference_advisor_tests PRIVATE automind_core)
    automindai_enable_warnings(inference_advisor_tests)
    if(MSVC)
        target_compile_options(inference_advisor_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(inference_advisor_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME inference_advisor_tests COMMAND inference_advisor_tests)

    if(AUTOMINDAI_ENABLE_ONNXRUNTIME_GENAI)
        add_executable(onnxruntime_genai_model_smoke
            tests/onnxruntime_genai_model_smoke.cpp)
        target_link_libraries(onnxruntime_genai_model_smoke PRIVATE automind_core)
        automindai_enable_warnings(onnxruntime_genai_model_smoke)
    endif()
endif()


find_package(Python3 QUIET COMPONENTS Interpreter)
if(BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(
        NAME avatar_glb_contract_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_validate_avatar_glb.py
    )
    set_tests_properties(avatar_glb_contract_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME device_gateway_service_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_device_gateway.py
    )
    set_tests_properties(device_gateway_service_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME device_gateway_oauth_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_device_gateway_oauth.py
    )
    set_tests_properties(device_gateway_oauth_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME device_gateway_persistence_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_device_gateway_persistence.py
    )
    set_tests_properties(device_gateway_persistence_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME device_gateway_schema_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_device_gateway_schema.py
    )
    set_tests_properties(device_gateway_schema_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME canora_worker_contract_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_canora_worker_contract.py
    )
    add_test(
        NAME whisper_stt_worker_contract_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_whisper_stt_worker_contract.py
    )
    set_tests_properties(whisper_stt_worker_contract_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME qwen3_tts_worker_contract_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qwen3_tts_worker_contract.py
    )
    set_tests_properties(qwen3_tts_worker_contract_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
    set_tests_properties(canora_worker_contract_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME russian_forced_aligner_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_russian_forced_aligner.py
    )
    set_tests_properties(russian_forced_aligner_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    if(TARGET automind_qt_voice)
        add_executable(canora_voice_engine_qt_test
            tests/canora_voice_engine_qt_test.cpp
        )
        target_link_libraries(canora_voice_engine_qt_test PRIVATE
            Qt6::Core automind_qt_voice
        )
        target_compile_definitions(canora_voice_engine_qt_test PRIVATE
            AUTOMINDAI_TEST_PYTHON_EXECUTABLE="${Python3_EXECUTABLE}"
            AUTOMINDAI_TEST_FAKE_WORKER_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake_canora_worker.py"
        )
        automindai_enable_warnings(canora_voice_engine_qt_test)
        if(MSVC)
            target_compile_options(canora_voice_engine_qt_test PRIVATE /UNDEBUG)
        else()
            target_compile_options(canora_voice_engine_qt_test PRIVATE -UNDEBUG)
        endif()
        add_test(NAME canora_voice_engine_qt_test COMMAND canora_voice_engine_qt_test)

        add_executable(qwen3_tts_voice_engine_qt_test
            tests/qwen3_tts_voice_engine_qt_test.cpp
        )
        target_link_libraries(qwen3_tts_voice_engine_qt_test PRIVATE
            Qt6::Core automind_qt_voice
        )
        target_compile_definitions(qwen3_tts_voice_engine_qt_test PRIVATE
            AUTOMINDAI_TEST_PYTHON_EXECUTABLE="${Python3_EXECUTABLE}"
            AUTOMINDAI_TEST_FAKE_WORKER_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests/fake_qwen3_tts_worker.py"
        )
        automindai_enable_warnings(qwen3_tts_voice_engine_qt_test)
        if(MSVC)
            target_compile_options(qwen3_tts_voice_engine_qt_test PRIVATE /UNDEBUG)
        else()
            target_compile_options(qwen3_tts_voice_engine_qt_test PRIVATE -UNDEBUG)
        endif()
        add_test(NAME qwen3_tts_voice_engine_qt_test COMMAND qwen3_tts_voice_engine_qt_test)
    endif()

    add_test(
        NAME unreal_companion_client_contract_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_unreal_companion_client_contract.py
    )
    set_tests_properties(unreal_companion_client_contract_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME voice_viseme_integration_contract_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_voice_viseme_integration_contract.py
    )
    set_tests_properties(voice_viseme_integration_contract_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME avatar_runtime_morph_contract_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_avatar_runtime_morph_contract.py
    )
    set_tests_properties(avatar_runtime_morph_contract_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )

    add_test(
        NAME glb_morph_metadata_extraction_tests
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_extract_glb_morph_metadata.py
    )
    set_tests_properties(glb_morph_metadata_extraction_tests PROPERTIES
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()

if(BUILD_TESTING AND TARGET automind_qt_hardware)
    add_executable(hardware_sensor_worker_qt_test
        tests/hardware_sensor_worker_qt_test.cpp
    )
    target_link_libraries(hardware_sensor_worker_qt_test PRIVATE automind_qt_hardware Qt6::Core)
    automindai_enable_warnings(hardware_sensor_worker_qt_test)
    if(MSVC)
        target_compile_options(hardware_sensor_worker_qt_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(hardware_sensor_worker_qt_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME hardware_sensor_worker_qt_test COMMAND hardware_sensor_worker_qt_test)

    add_executable(hardware_telemetry_aggregator_qt_test
        tests/hardware_telemetry_aggregator_qt_test.cpp
    )
    target_link_libraries(hardware_telemetry_aggregator_qt_test PRIVATE automind_qt_hardware Qt6::Core)
    automindai_enable_warnings(hardware_telemetry_aggregator_qt_test)
    if(MSVC)
        target_compile_options(hardware_telemetry_aggregator_qt_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(hardware_telemetry_aggregator_qt_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME hardware_telemetry_aggregator_qt_test COMMAND hardware_telemetry_aggregator_qt_test)
endif()

if(BUILD_TESTING AND WIN32)
    add_executable(windows_hardware_inventory_test
        tests/windows_hardware_inventory_test.cpp
    )
    target_link_libraries(windows_hardware_inventory_test PRIVATE automind_windows_hardware)
    automindai_enable_warnings(windows_hardware_inventory_test)
    if(MSVC)
        target_compile_options(windows_hardware_inventory_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(windows_hardware_inventory_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME windows_hardware_inventory_test COMMAND windows_hardware_inventory_test)

    add_executable(windows_device_inventory_test
        tests/windows_device_inventory_test.cpp
    )
    target_link_libraries(windows_device_inventory_test PRIVATE automind_windows_hardware)
    automindai_enable_warnings(windows_device_inventory_test)
    if(MSVC)
        target_compile_options(windows_device_inventory_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(windows_device_inventory_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME windows_device_inventory_test COMMAND windows_device_inventory_test)
endif()

if(BUILD_TESTING AND TARGET Qt6::Core)
    add_executable(companion_protocol_qt_test
        tests/companion_protocol_qt_test.cpp
        src/companion/companion_protocol.cpp
        src/companion/companion_protocol.hpp
    )
    target_include_directories(companion_protocol_qt_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/companion
    )
    target_link_libraries(companion_protocol_qt_test PRIVATE Qt6::Core)
    automindai_enable_warnings(companion_protocol_qt_test)
    # Keep assert-based checks active in Release builds.
    if(MSVC)
        target_compile_options(companion_protocol_qt_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(companion_protocol_qt_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME companion_protocol_qt_test COMMAND companion_protocol_qt_test)
endif()

if(BUILD_TESTING AND Qt6WebSockets_FOUND AND TARGET Qt6::Core)
    add_executable(companion_server_qt_test
        tests/companion_server_qt_test.cpp
        src/companion/companion_server.cpp
        src/companion/companion_server.hpp
        src/companion/companion_protocol.cpp
        src/companion/companion_protocol.hpp
    )
    set_target_properties(companion_server_qt_test PROPERTIES AUTOMOC ON)
    target_include_directories(companion_server_qt_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/companion
    )
    target_link_libraries(companion_server_qt_test PRIVATE
        Qt6::Core Qt6::WebSockets
    )
    automindai_enable_warnings(companion_server_qt_test)
    if(MSVC)
        target_compile_options(companion_server_qt_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(companion_server_qt_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME companion_server_qt_test COMMAND companion_server_qt_test)
endif()

if(BUILD_TESTING AND TARGET automindai_gui)
    add_executable(avatar_asset_qt_test
        tests/avatar_asset_qt_test.cpp
    )
    target_link_libraries(avatar_asset_qt_test PRIVATE Qt6::Core Qt6::Gui)
    automindai_enable_warnings(avatar_asset_qt_test)
    if(MSVC)
        target_compile_options(avatar_asset_qt_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(avatar_asset_qt_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME avatar_asset_qt_test COMMAND avatar_asset_qt_test "${CMAKE_CURRENT_SOURCE_DIR}/assets/assistant_portrait_speaking.jpg")

    add_executable(folder_dialog_adapter_qt_test
        tests/folder_dialog_adapter_qt_test.cpp
        src/gui/folder_dialog_adapter.cpp
        src/gui/folder_dialog_adapter.hpp
    )
    set_target_properties(folder_dialog_adapter_qt_test PROPERTIES AUTOMOC ON)
    target_include_directories(folder_dialog_adapter_qt_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
    )
    target_link_libraries(folder_dialog_adapter_qt_test PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2
    )
    automindai_enable_warnings(folder_dialog_adapter_qt_test)
    if(MSVC)
        target_compile_options(folder_dialog_adapter_qt_test PRIVATE /UNDEBUG)
    else()
        target_compile_options(folder_dialog_adapter_qt_test PRIVATE -UNDEBUG)
    endif()
    add_test(NAME folder_dialog_adapter_qt_test COMMAND folder_dialog_adapter_qt_test)
    set_tests_properties(folder_dialog_adapter_qt_test PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(avatar_presentation_bridge_qt_test
        tests/avatar_presentation_bridge_qt_test.cpp
        src/gui/avatar_presentation_bridge.cpp
        src/gui/avatar_presentation_bridge.hpp
        src/gui/profile_controller.cpp
        src/gui/profile_controller.hpp
    )
    set_target_properties(avatar_presentation_bridge_qt_test PROPERTIES AUTOMOC ON)
    target_include_directories(avatar_presentation_bridge_qt_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
    )
    target_link_libraries(avatar_presentation_bridge_qt_test PRIVATE
        Qt6::Core automind_core
    )
    automindai_enable_warnings(avatar_presentation_bridge_qt_test)
    add_test(NAME avatar_presentation_bridge_qt_test COMMAND avatar_presentation_bridge_qt_test)
endif()



if(BUILD_TESTING AND TARGET automindai_gui)
    add_executable(profile_controller_qt_test
        tests/profile_controller_qt_test.cpp
        src/gui/profile_controller.cpp
        src/gui/profile_controller.hpp
    )
    set_target_properties(profile_controller_qt_test PROPERTIES AUTOMOC ON)
    target_include_directories(profile_controller_qt_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
    )
    target_link_libraries(profile_controller_qt_test PRIVATE Qt6::Core)
    automindai_enable_warnings(profile_controller_qt_test)
    add_test(NAME profile_controller_qt_test COMMAND profile_controller_qt_test)
endif()

if(BUILD_TESTING AND TARGET automindai_gui AND TARGET Qt6::Core AND TARGET Qt6::Widgets)
    add_executable(backup_controller_qt_tests
        tests/backup_controller_qt_test.cpp
        src/gui/backup_controller.cpp
        src/gui/backup_controller.hpp
        src/gui/artifact_registry_controller.cpp
        src/gui/artifact_registry_controller.hpp
    )
    set_target_properties(backup_controller_qt_tests PROPERTIES AUTOMOC ON)
    target_include_directories(backup_controller_qt_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
    )
    target_link_libraries(backup_controller_qt_tests PRIVATE
        Qt6::Core Qt6::Widgets automind_core
    )
    automindai_enable_warnings(backup_controller_qt_tests)
    if(MSVC)
        target_compile_options(backup_controller_qt_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(backup_controller_qt_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME backup_controller_qt_tests COMMAND backup_controller_qt_tests)
endif()

if(BUILD_TESTING AND AUTOMINDAI_BUILD_QT_TRAINING_TESTS AND
   AUTOMINDAI_QT_GUI_FOUND AND Qt6Network_FOUND AND
   TARGET Qt6::Core AND TARGET Qt6::Network AND TARGET automind_qt_training)
    add_executable(training_orchestrator_contract_tests
        tests/training_orchestrator_contract_tests.cpp
    )
    set_target_properties(training_orchestrator_contract_tests PROPERTIES AUTOMOC ON)
    target_link_libraries(training_orchestrator_contract_tests PRIVATE
        automind_qt_training Qt6::Core Qt6::Network)
    automindai_enable_warnings(training_orchestrator_contract_tests)
    if(MSVC)
        target_compile_options(training_orchestrator_contract_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(training_orchestrator_contract_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME training_orchestrator_contract_tests COMMAND training_orchestrator_contract_tests)
endif()

if(BUILD_TESTING AND Qt6Network_FOUND AND TARGET Qt6::Gui)
    add_executable(chat_controller_qt_test
        tests/chat_controller_qt_test.cpp
        src/gui/chat_controller.cpp
        src/gui/chat_controller.hpp
        src/gui/devagent_control_client.cpp
        src/gui/devagent_control_client.hpp
    )
    set_target_properties(chat_controller_qt_test PROPERTIES AUTOMOC ON)
    target_include_directories(chat_controller_qt_test PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
    )
    target_link_libraries(chat_controller_qt_test PRIVATE
        Qt6::Core Qt6::Gui Qt6::Network automind_qt_transport
    )
    automindai_enable_warnings(chat_controller_qt_test)
    add_test(NAME chat_controller_qt_test COMMAND chat_controller_qt_test)
endif()

configure_file(config/default.ini config/default.ini COPYONLY)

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

    add_library(throwing_destroy_test_plugin MODULE tests/plugins/throwing_destroy_plugin.cpp)
    target_include_directories(throwing_destroy_test_plugin PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    set_target_properties(throwing_destroy_test_plugin PROPERTIES
        PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/throwing_destroy_plugins"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/throwing_destroy_plugins"
    )
    automindai_enable_warnings(throwing_destroy_test_plugin)

    add_executable(glb_morph_adapter_tests tests/glb_morph_adapter_tests.cpp)
    target_link_libraries(glb_morph_adapter_tests PRIVATE automind_core)
    automindai_enable_warnings(glb_morph_adapter_tests)
    if(MSVC)
        target_compile_options(glb_morph_adapter_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(glb_morph_adapter_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME glb_morph_adapter_tests COMMAND glb_morph_adapter_tests)

    add_executable(avatar_controller_tests tests/avatar_controller_tests.cpp)
    target_link_libraries(avatar_controller_tests PRIVATE automind_core)
    automindai_enable_warnings(avatar_controller_tests)
    add_test(NAME avatar_controller_tests COMMAND avatar_controller_tests)

    # Keep the voice contracts in the standard CTest suite. These tests are
    # intentionally independent of Qt/Android SDKs and run on host builds.
    foreach(voice_test IN ITEMS viseme_timeline_tests voice_engine_tests voice_activity_detector_tests)
        add_executable(${voice_test} tests/${voice_test}.cpp)
        target_link_libraries(${voice_test} PRIVATE automind_core)
        automindai_enable_warnings(${voice_test})
        if(MSVC)
            target_compile_options(${voice_test} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${voice_test} PRIVATE -UNDEBUG)
        endif()
        add_test(NAME ${voice_test} COMMAND ${voice_test})
    endforeach()

    add_executable(avatar_activity_arbiter_tests tests/avatar_activity_arbiter_tests.cpp)
    target_include_directories(avatar_activity_arbiter_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    automindai_enable_warnings(avatar_activity_arbiter_tests)
    add_test(NAME avatar_activity_arbiter_tests COMMAND avatar_activity_arbiter_tests)

    add_executable(ai_core_tests tests/ai_core_tests.cpp)
    target_link_libraries(ai_core_tests PRIVATE automind_core)
    automindai_enable_warnings(ai_core_tests)
    add_test(NAME ai_core_tests COMMAND ai_core_tests)

    add_executable(ai_memory_integration_tests tests/ai_memory_integration_tests.cpp)
    target_link_libraries(ai_memory_integration_tests PRIVATE automind_core)
    automindai_enable_warnings(ai_memory_integration_tests)
    add_test(NAME ai_memory_integration_tests COMMAND ai_memory_integration_tests)

    if(AUTOMINDAI_ENABLE_POSTGRES)
        add_executable(postgres_memory_integration tests/postgres_memory_integration.cpp)
        target_link_libraries(postgres_memory_integration PRIVATE automind_core)
        automindai_enable_warnings(postgres_memory_integration)
        add_test(NAME postgres_memory_integration COMMAND postgres_memory_integration)
    endif()

    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE automind_core)
    target_compile_definitions(core_tests PRIVATE
        AUTOMINDAI_TEST_PLUGIN_PATH="$<TARGET_FILE:test_plugin>"
        AUTOMINDAI_BAD_TEST_PLUGIN_PATH="$<TARGET_FILE:bad_test_plugin>"
        AUTOMINDAI_THROWING_DESTROY_PLUGIN_PATH="$<TARGET_FILE:throwing_destroy_test_plugin>")
    add_dependencies(core_tests test_plugin bad_test_plugin throwing_destroy_test_plugin)
    automindai_enable_warnings(core_tests)
    add_test(NAME core_tests COMMAND core_tests)

    add_executable(learning_control_tests tests/learning_control_tests.cpp)
    target_link_libraries(learning_control_tests PRIVATE automind_core)
    automindai_enable_warnings(learning_control_tests)
    if(MSVC)
        target_compile_options(learning_control_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(learning_control_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME learning_control_tests COMMAND learning_control_tests)

    add_executable(background_job_store_tests tests/background_job_store_tests.cpp)
    target_link_libraries(background_job_store_tests PRIVATE automind_core)
    automindai_enable_warnings(background_job_store_tests)
    if(MSVC)
        target_compile_options(background_job_store_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(background_job_store_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME background_job_store_tests COMMAND background_job_store_tests)

    add_executable(background_job_scheduler_tests tests/background_job_scheduler_tests.cpp)
    target_link_libraries(background_job_scheduler_tests PRIVATE automind_core)
    automindai_enable_warnings(background_job_scheduler_tests)
    if(MSVC)
        target_compile_options(background_job_scheduler_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(background_job_scheduler_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME background_job_scheduler_tests COMMAND background_job_scheduler_tests)

    add_executable(background_job_service_tests tests/background_job_service_tests.cpp)
    target_link_libraries(background_job_service_tests PRIVATE automind_core)
    automindai_enable_warnings(background_job_service_tests)
    if(MSVC)
        target_compile_options(background_job_service_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(background_job_service_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME background_job_service_tests COMMAND background_job_service_tests)

    add_executable(training_gateway_contract_tests tests/training_gateway_contract_tests.cpp)
    target_link_libraries(training_gateway_contract_tests PRIVATE automind_core)
    automindai_enable_warnings(training_gateway_contract_tests)
    if(MSVC)
        target_compile_options(training_gateway_contract_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(training_gateway_contract_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME training_gateway_contract_tests COMMAND training_gateway_contract_tests)

    add_executable(sandbox_manager_tests tests/sandbox_manager_tests.cpp)
    target_link_libraries(sandbox_manager_tests PRIVATE automind_core)
    automindai_enable_warnings(sandbox_manager_tests)
    if(MSVC)
        target_compile_options(sandbox_manager_tests PRIVATE /UNDEBUG)
    else()
        target_compile_options(sandbox_manager_tests PRIVATE -UNDEBUG)
    endif()
    add_test(NAME sandbox_manager_tests COMMAND sandbox_manager_tests)
    add_test(NAME cli_help COMMAND automindai --help)
    add_test(NAME cli_version COMMAND automindai --version)
    add_test(NAME cli_decode_dtc COMMAND automindai --decode-dtc 0301)
    set_tests_properties(cli_decode_dtc PROPERTIES PASS_REGULAR_EXPRESSION "P0301")
    add_test(NAME cli_rejects_empty_dtc COMMAND ${CMAKE_COMMAND}
        -DPROGRAM=$<TARGET_FILE:automindai> -DCASE=empty_dtc
        "-DEXPECT=DTC must be exactly four hexadecimal characters"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_cli_failure.cmake")
    add_test(NAME cli_config_check COMMAND automindai --check-config
        --config "${CMAKE_CURRENT_SOURCE_DIR}/config/default.ini")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/unrelated-working-directory")
    add_test(NAME cli_default_config_from_other_cwd COMMAND automindai --check-config)
    set_tests_properties(cli_default_config_from_other_cwd PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/unrelated-working-directory")
    add_test(NAME cli_assistant_profile COMMAND automindai --assistant-profile
        --config "${CMAKE_CURRENT_SOURCE_DIR}/config/default.ini")
    add_test(NAME cli_rejects_invalid_assistant_profile COMMAND ${CMAKE_COMMAND}
        -DPROGRAM=$<TARGET_FILE:automindai> -DCASE=invalid_assistant
        -DCONFIG=${CMAKE_CURRENT_SOURCE_DIR}/tests/config_invalid_assistant.ini
        -DEXPECT=assistant.avatar_style
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_cli_failure.cmake")
    add_test(NAME cli_rejects_invalid_autoload_strict COMMAND ${CMAKE_COMMAND}
        -DPROGRAM=$<TARGET_FILE:automindai> -DCASE=invalid_autoload
        -DCONFIG=${CMAKE_CURRENT_SOURCE_DIR}/tests/config_invalid_autoload.ini
        "-DEXPECT=modules.autoload must be true/false or 1/0"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_cli_failure.cmake")
endif()


if(BUILD_TESTING)
    file(GLOB AUTOMINDAI_PATCH_TESTS
        CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*_tests.cpp"
    )

    foreach(test_source IN LISTS AUTOMINDAI_PATCH_TESTS)
        get_filename_component(test_name
            "${test_source}" NAME_WE)

        if(test_name STREQUAL "ai_core_tests")
            continue()
        endif()

        # This contract test includes Qt headers and is created only by the
        # explicit Qt desktop test block above. Never auto-add it to headless
        # core builds through the generic *_tests.cpp glob.
        if(test_name STREQUAL "training_orchestrator_contract_tests" AND
           (NOT AUTOMINDAI_BUILD_QT_TRAINING_TESTS OR NOT TARGET automind_qt_training))
            continue()
        endif()

        if(NOT TARGET "${test_name}")
            add_executable("${test_name}" "${test_source}")
            target_link_libraries("${test_name}"
                PRIVATE automind_core
            )
            automindai_enable_warnings("${test_name}")
            add_test(NAME "${test_name}" COMMAND "${test_name}")
        endif()

        # Keep assert() active in Release: current tests perform setup inside assert expressions.
        if(MSVC)
            target_compile_options("${test_name}" PRIVATE /UNDEBUG)
        else()
            target_compile_options("${test_name}" PRIVATE -UNDEBUG)
        endif()
    endforeach()
endif()
