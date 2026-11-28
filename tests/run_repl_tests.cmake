execute_process(
    COMMAND "${TEST_EXECUTABLE}" --write-input
    RESULT_VARIABLE input_result
    OUTPUT_FILE "${TEST_INPUT}"
    ERROR_VARIABLE input_errors
)

if(NOT "${input_result}" STREQUAL "0")
    message(FATAL_ERROR "Unable to generate test input (${input_result})\n${input_errors}")
endif()

execute_process(
    COMMAND "${TEST_EXECUTABLE}"
    INPUT_FILE "${TEST_INPUT}"
    RESULT_VARIABLE test_result
    OUTPUT_VARIABLE test_output
    ERROR_VARIABLE test_errors
)

if(NOT "${test_result}" STREQUAL "0")
    message(FATAL_ERROR "REPL tests failed (${test_result})\n${test_output}\n${test_errors}")
endif()

if(NOT test_output MATCHES "check, c - Record arguments")
    message(FATAL_ERROR "Help did not retain the copied aliases and text\n${test_output}")
endif()

foreach(expected_error IN ITEMS
    "Unknown command"
    "Unknown subcommand"
    "Unterminated quote"
    "Trailing backslash"
    "Empty keyword name"
    "Duplicate keyword argument"
    "Too many positional arguments"
    "Too many keyword arguments"
    "Line too long or contains NUL"
    "Expected executor failure"
)
    string(FIND "${test_errors}" "${expected_error}" error_position)

    if(error_position EQUAL -1)
        message(FATAL_ERROR "Missing expected error: ${expected_error}\n${test_errors}")
    endif()
endforeach()
