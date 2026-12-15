if(NOT DEFINED PROGRAM OR NOT DEFINED CASE OR NOT DEFINED EXPECT)
    message(FATAL_ERROR "PROGRAM, CASE and EXPECT are required")
endif()

if(CASE STREQUAL "empty_dtc")
    execute_process(
        COMMAND "${PROGRAM}" --decode-dtc ""
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
elseif(CASE STREQUAL "invalid_autoload")
    execute_process(
        COMMAND "${PROGRAM}" --check-config --config "${CONFIG}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
elseif(CASE STREQUAL "invalid_assistant")
    execute_process(
        COMMAND "${PROGRAM}" --check-config --config "${CONFIG}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
else()
    message(FATAL_ERROR "Unknown CASE: ${CASE}")
endif()

if(result EQUAL 0)
    message(FATAL_ERROR "Command unexpectedly succeeded. stdout=[${output}] stderr=[${error}]")
endif()
string(CONCAT combined_output "${output}" "${error}")
string(FIND "${combined_output}" "${EXPECT}" match_index)
if(match_index EQUAL -1)
    message(FATAL_ERROR "Expected error text not found: ${EXPECT}. stdout=[${output}] stderr=[${error}]")
endif()
message(STATUS "Command rejected input with expected error: ${EXPECT}")
