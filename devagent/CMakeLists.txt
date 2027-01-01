cmake_minimum_required(VERSION 3.20)
project(AutoMindAI_DevAgent VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)

option(AUTOMINDAI_BUILD_TESTS "Build unit tests" ON)
option(AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM
       "Enable loopback-only local model inference for DevAgent" OFF)

if(AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "The guarded local DevAgent model transport currently supports Linux only.")
    endif()
    find_package(CURL REQUIRED)
endif()

if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sqlite-amalgamation/sqlite3.c")
    enable_language(C)
    add_library(automindai_sqlite STATIC third_party/sqlite-amalgamation/sqlite3.c)
    target_include_directories(automindai_sqlite PUBLIC third_party/sqlite-amalgamation)
    target_compile_definitions(automindai_sqlite PRIVATE SQLITE_THREADSAFE=1)
    # SQLite is a vendored third-party amalgamation. Keep project warnings strict,
    # but do not turn upstream compiler-specific warnings into build failures.
    if(MSVC)
        target_compile_options(automindai_sqlite PRIVATE /W0)
    else()
        target_compile_options(automindai_sqlite PRIVATE -w)
    endif()
    set_target_properties(automindai_sqlite PROPERTIES POSITION_INDEPENDENT_CODE ON)
    set(AUTOMINDAI_SQLITE_TARGET automindai_sqlite)
else()
    find_package(SQLite3 REQUIRED)
    set(AUTOMINDAI_SQLITE_TARGET SQLite::SQLite3)
endif()

add_library(automindai_core
    src/resource_policy.cpp
    src/adaptive_workspace.cpp
    src/resource_monitor.cpp
    src/system_resource_sampler.cpp
    src/resource_aware_scheduler.cpp
    src/scheduler.cpp
    src/runtime_service.cpp
    src/runtime_worker_pool.cpp
    src/runtime_supervisor.cpp
    src/runtime_host.cpp
    src/task_handler_registry.cpp
    src/runtime_control.cpp
    src/systemd_notifier.cpp
    src/restricted_process_executor.cpp
    src/build_test_engine.cpp
    src/compiler_toolchain.cpp
    src/bubblewrap_sandbox_executor.cpp
    src/audit_log.cpp
    src/apsds.cpp
    src/developer_agent.cpp
    src/rust_evolution_task.cpp
    src/rust_evolution_audit.cpp
    src/rust_evolution_qa.cpp
    src/rust_evolution_source_qa.cpp
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(automindai_core PRIVATE
        src/git_patch_verifier.cpp
        src/candidate_snapshot_engine.cpp)
endif()
target_include_directories(automindai_core PUBLIC include)
if(AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM)
    target_sources(automindai_core PRIVATE
        src/local_model_http_transport.cpp
        src/code_proposal_engine.cpp
        src/unified_diff_generator.cpp
        "${CMAKE_CURRENT_SOURCE_DIR}/../src/ai/openai_compatible_provider.cpp")
    target_include_directories(automindai_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../src")
    target_link_libraries(automindai_core PUBLIC CURL::libcurl)
    target_compile_definitions(automindai_core PUBLIC AUTOMINDAI_HAS_LOCAL_LLM=1)
endif()
target_compile_features(automindai_core PUBLIC cxx_std_20)
target_link_libraries(automindai_core PUBLIC ${AUTOMINDAI_SQLITE_TARGET})
if(WIN32)
    target_link_libraries(automindai_core PUBLIC advapi32)
endif()

if(MSVC)
    target_compile_options(automindai_core PRIVATE /W4 /WX)
else()
    target_compile_options(automindai_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

add_executable(automindai-devagent src/main.cpp)
target_link_libraries(automindai-devagent PRIVATE automindai_core)
target_compile_definitions(automindai-devagent PRIVATE
    AUTOMINDAI_VERSION="${PROJECT_VERSION}")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(automindai-devagent PRIVATE
        AUTOMINDAI_DEFAULT_CXX_COMPILER="${CMAKE_CXX_COMPILER}"
        AUTOMINDAI_DEFAULT_CXX_COMPILER_ID="${CMAKE_CXX_COMPILER_ID}")
endif()
if(MSVC)
    target_compile_options(automindai-devagent PRIVATE /W4 /WX)
else()
    target_compile_options(automindai-devagent PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

install(TARGETS automindai_core automindai-devagent
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(FILES deploy/systemd/automindai-devagent.service
            DESTINATION lib/systemd/system)
endif()

if(AUTOMINDAI_BUILD_TESTS)
    enable_testing()
    # The test suite uses assert() for both checks and fixture setup. Keep
    # assertions enabled even in Release builds so test side effects execute.
    if(MSVC)
        add_compile_options(/UNDEBUG)
    else()
        add_compile_options(-UNDEBUG)
    endif()

    add_executable(automindai_adaptive_workspace_tests tests/adaptive_workspace_tests.cpp)
    target_link_libraries(automindai_adaptive_workspace_tests PRIVATE automindai_core)
    add_test(NAME automindai_adaptive_workspace_tests COMMAND automindai_adaptive_workspace_tests)

    add_executable(automindai_resource_policy_tests tests/resource_policy_tests.cpp)
    target_link_libraries(automindai_resource_policy_tests PRIVATE automindai_core)
    add_test(NAME automindai_resource_policy_tests COMMAND automindai_resource_policy_tests)

    add_executable(automindai_scheduler_tests tests/scheduler_tests.cpp)
    target_link_libraries(automindai_scheduler_tests PRIVATE automindai_core)
    add_test(NAME automindai_scheduler_tests COMMAND automindai_scheduler_tests)

    add_executable(automindai_resource_monitor_tests tests/resource_monitor_tests.cpp)
    target_link_libraries(automindai_resource_monitor_tests PRIVATE automindai_core)
    add_test(NAME automindai_resource_monitor_tests COMMAND automindai_resource_monitor_tests)

    add_executable(automindai_system_resource_sampler_tests tests/system_resource_sampler_tests.cpp)
    target_link_libraries(automindai_system_resource_sampler_tests PRIVATE automindai_core)
    add_test(NAME automindai_system_resource_sampler_tests COMMAND automindai_system_resource_sampler_tests)

    add_executable(automindai_resource_aware_scheduler_tests tests/resource_aware_scheduler_tests.cpp)
    target_link_libraries(automindai_resource_aware_scheduler_tests PRIVATE automindai_core)
    add_test(NAME automindai_resource_aware_scheduler_tests COMMAND automindai_resource_aware_scheduler_tests)

    add_executable(automindai_runtime_service_tests tests/runtime_service_tests.cpp)
    target_link_libraries(automindai_runtime_service_tests PRIVATE automindai_core)
    add_test(NAME automindai_runtime_service_tests COMMAND automindai_runtime_service_tests)

    add_executable(automindai_runtime_worker_pool_tests tests/runtime_worker_pool_tests.cpp)
    target_link_libraries(automindai_runtime_worker_pool_tests PRIVATE automindai_core)
    add_test(NAME automindai_runtime_worker_pool_tests COMMAND automindai_runtime_worker_pool_tests)

    add_executable(automindai_runtime_supervisor_tests tests/runtime_supervisor_tests.cpp)
    target_link_libraries(automindai_runtime_supervisor_tests PRIVATE automindai_core)
    add_test(NAME automindai_runtime_supervisor_tests COMMAND automindai_runtime_supervisor_tests)

    add_executable(automindai_runtime_host_tests tests/runtime_host_tests.cpp)
    target_link_libraries(automindai_runtime_host_tests PRIVATE automindai_core)
    add_test(NAME automindai_runtime_host_tests COMMAND automindai_runtime_host_tests)

    add_executable(automindai_task_handler_registry_tests tests/task_handler_registry_tests.cpp)
    target_link_libraries(automindai_task_handler_registry_tests PRIVATE automindai_core)
    add_test(NAME automindai_task_handler_registry_tests COMMAND automindai_task_handler_registry_tests)

    add_executable(automindai_runtime_control_tests tests/runtime_control_tests.cpp)
    target_link_libraries(automindai_runtime_control_tests PRIVATE automindai_core)
    add_test(NAME automindai_runtime_control_tests COMMAND automindai_runtime_control_tests)
    set_tests_properties(automindai_runtime_control_tests PROPERTIES TIMEOUT 30)

    add_test(NAME automindai_cli_help COMMAND automindai-devagent --help)
    add_test(NAME automindai_cli_version COMMAND automindai-devagent --version)
    add_test(NAME automindai_cli_audit_requires_workspace COMMAND automindai-devagent audit)
    add_test(NAME automindai_cli_offline_audit_requires_workspace COMMAND automindai-devagent offline-audit)
    set_tests_properties(automindai_cli_offline_audit_requires_workspace PROPERTIES WILL_FAIL TRUE)
    set_tests_properties(automindai_cli_audit_requires_workspace PROPERTIES WILL_FAIL TRUE)

    add_executable(automindai_restricted_process_executor_tests tests/restricted_process_executor_tests.cpp)
    target_link_libraries(automindai_restricted_process_executor_tests PRIVATE automindai_core)
    # Build the sandbox child with a standalone compiler invocation. Global
    # sanitizer linker flags otherwise still inject ASan into the helper even
    # when target-level -fno-sanitize options are supplied. ASan reserves a
    # large virtual address range which conflicts with the executor's RLIMIT_AS.
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        set(AUTOMINDAI_EXECUTOR_TEST_HELPER_PATH
            "${CMAKE_CURRENT_BINARY_DIR}/executor_test_helper/automindai_executor_test_helper")
        add_custom_command(
            OUTPUT "${AUTOMINDAI_EXECUTOR_TEST_HELPER_PATH}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory
                    "${CMAKE_CURRENT_BINARY_DIR}/executor_test_helper"
            COMMAND "${CMAKE_CXX_COMPILER}" -std=c++20 -O0
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/executor_test_helper.cpp"
                    -o "${AUTOMINDAI_EXECUTOR_TEST_HELPER_PATH}"
            DEPENDS tests/executor_test_helper.cpp
            VERBATIM
        )
        add_custom_target(automindai_executor_test_helper_build
            DEPENDS "${AUTOMINDAI_EXECUTOR_TEST_HELPER_PATH}")
        set(AUTOMINDAI_EXECUTOR_TEST_HELPER_TARGET automindai_executor_test_helper_build)
    else()
        add_executable(automindai_executor_test_helper tests/executor_test_helper.cpp)
        set(AUTOMINDAI_EXECUTOR_TEST_HELPER_PATH "$<TARGET_FILE:automindai_executor_test_helper>")
        set(AUTOMINDAI_EXECUTOR_TEST_HELPER_TARGET automindai_executor_test_helper)
    endif()
    add_dependencies(automindai_restricted_process_executor_tests
        ${AUTOMINDAI_EXECUTOR_TEST_HELPER_TARGET})
    target_compile_definitions(automindai_restricted_process_executor_tests PRIVATE
        AUTOMINDAI_EXECUTOR_TEST_HELPER_PATH="${AUTOMINDAI_EXECUTOR_TEST_HELPER_PATH}"
    )
    add_test(NAME automindai_restricted_process_executor_tests COMMAND automindai_restricted_process_executor_tests)
    set_tests_properties(automindai_restricted_process_executor_tests PROPERTIES SKIP_RETURN_CODE 77)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME automindai_restricted_process_executor_fail_closed_tests
                 COMMAND automindai_restricted_process_executor_tests --verify-landlock-unavailable)
        set_tests_properties(automindai_restricted_process_executor_fail_closed_tests PROPERTIES TIMEOUT 10)
    endif()

    add_executable(automindai_build_test_engine_tests tests/build_test_engine_tests.cpp)
    target_link_libraries(automindai_build_test_engine_tests PRIVATE automindai_core)
    add_test(NAME automindai_build_test_engine_tests COMMAND automindai_build_test_engine_tests)
    set_tests_properties(automindai_build_test_engine_tests PROPERTIES SKIP_RETURN_CODE 77)

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(automindai_compiler_toolchain_tests tests/compiler_toolchain_tests.cpp)
        target_link_libraries(automindai_compiler_toolchain_tests PRIVATE automindai_core)
        add_test(NAME automindai_compiler_toolchain_tests COMMAND automindai_compiler_toolchain_tests)
    endif()
    set_tests_properties(automindai_build_test_engine_tests PROPERTIES TIMEOUT 180)

    add_executable(automindai_bubblewrap_sandbox_executor_tests tests/bubblewrap_sandbox_executor_tests.cpp)
    target_link_libraries(automindai_bubblewrap_sandbox_executor_tests PRIVATE automindai_core)
    add_test(NAME automindai_bubblewrap_sandbox_executor_tests COMMAND automindai_bubblewrap_sandbox_executor_tests)

    add_executable(automindai_audit_log_tests tests/audit_log_tests.cpp)
    target_link_libraries(automindai_audit_log_tests PRIVATE automindai_core)
    add_test(NAME automindai_audit_log_tests COMMAND automindai_audit_log_tests)

    add_executable(automindai_rust_evolution_task_tests tests/rust_evolution_task_tests.cpp)
    target_link_libraries(automindai_rust_evolution_task_tests PRIVATE automindai_core)
    add_test(NAME automindai_rust_evolution_task_tests COMMAND automindai_rust_evolution_task_tests)

    add_executable(automindai_rust_evolution_audit_tests tests/rust_evolution_audit_tests.cpp)
    target_link_libraries(automindai_rust_evolution_audit_tests PRIVATE automindai_core)
    add_test(NAME automindai_rust_evolution_audit_tests COMMAND automindai_rust_evolution_audit_tests)
    set_tests_properties(automindai_rust_evolution_audit_tests PROPERTIES TIMEOUT 90)

    add_executable(automindai_rust_evolution_qa_tests tests/rust_evolution_qa_tests.cpp)
    target_link_libraries(automindai_rust_evolution_qa_tests PRIVATE automindai_core)
    add_test(NAME automindai_rust_evolution_qa_tests COMMAND automindai_rust_evolution_qa_tests)

    add_executable(automindai_apsds_tests tests/apsds_tests.cpp)
    target_link_libraries(automindai_apsds_tests PRIVATE automindai_core)
    add_test(NAME automindai_apsds_tests COMMAND automindai_apsds_tests)

    add_executable(automindai_developer_agent_tests tests/developer_agent_tests.cpp)
    target_link_libraries(automindai_developer_agent_tests PRIVATE automindai_core)
    add_test(NAME automindai_developer_agent_tests COMMAND automindai_developer_agent_tests)

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        if(AUTOMINDAI_DEVAGENT_ENABLE_LOCAL_LLM)
            add_executable(automindai_local_model_http_transport_tests
                tests/local_model_http_transport_tests.cpp)
            target_link_libraries(automindai_local_model_http_transport_tests PRIVATE automindai_core)
            add_test(NAME automindai_local_model_http_transport_tests
                     COMMAND automindai_local_model_http_transport_tests)

            add_executable(automindai_code_proposal_engine_tests
                tests/code_proposal_engine_tests.cpp)
            target_link_libraries(automindai_code_proposal_engine_tests PRIVATE automindai_core)
            add_test(NAME automindai_code_proposal_engine_tests
                     COMMAND automindai_code_proposal_engine_tests)
        endif()

        add_executable(automindai_candidate_snapshot_engine_tests
            tests/candidate_snapshot_engine_tests.cpp)
        target_link_libraries(automindai_candidate_snapshot_engine_tests PRIVATE automindai_core)
        add_test(NAME automindai_candidate_snapshot_engine_tests
                 COMMAND automindai_candidate_snapshot_engine_tests)

        add_executable(automindai_systemd_notifier_tests tests/systemd_notifier_tests.cpp)
        target_link_libraries(automindai_systemd_notifier_tests PRIVATE automindai_core)
        add_test(NAME automindai_systemd_notifier_tests COMMAND automindai_systemd_notifier_tests)
        set_tests_properties(automindai_systemd_notifier_tests PROPERTIES TIMEOUT 10)
    endif()
endif()
