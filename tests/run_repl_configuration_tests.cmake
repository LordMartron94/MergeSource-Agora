file(WRITE "${TEST_INPUT}" "help\nnot-registered\nexit\n")
file(WRITE "${TEST_INPUT}.disabled" "help\nexit\nquit\nfinish\n")

string(ASCII 27 escape)

foreach(mode IN ITEMS default always auto auto-color never plain empty slots alpha disabled)
    set(input_path "${TEST_INPUT}")

    if(mode STREQUAL "disabled")
        set(input_path "${TEST_INPUT}.disabled")
    endif()

    execute_process(
        COMMAND "${TEST_EXECUTABLE}" "${mode}"
        INPUT_FILE "${input_path}"
        RESULT_VARIABLE test_result
        OUTPUT_VARIABLE test_output
        ERROR_VARIABLE test_errors
    )

    if(NOT "${test_result}" STREQUAL "0")
        message(FATAL_ERROR "Configuration test ${mode} failed (${test_result})\n${test_output}\n${test_errors}")
    endif()

    set(prompt_color "${escape}[38;2;0;255;255m")
    set(help_color "${escape}[38;2;0;255;0m")
    set(error_color "${escape}[38;2;255;0;0m")

    if(mode STREQUAL "alpha")
        set(prompt_color "${escape}[38;2;128;0;128m")
        set(help_color "${escape}[38;2;0;128;128m")
        set(error_color "${escape}[38;2;128;0;127m")
    endif()

    string(FIND "${test_output}" "client%> " prompt_position)
    string(FIND "${test_output}" "${prompt_color}client%> ${escape}[0m" colored_prompt_position)
    string(FIND "${test_output}" "${help_color}finish" colored_help_position)
    string(FIND "${test_errors}" "${error_color}" colored_error_position)
    string(FIND "${test_errors}" "${escape}[0m\n" error_reset_position)

    if(mode STREQUAL "always" OR mode STREQUAL "auto-color" OR mode STREQUAL "plain" OR mode STREQUAL "slots" OR mode STREQUAL "alpha")
        if(prompt_position EQUAL -1)
            message(FATAL_ERROR "${mode}: the copied literal prompt was not emitted\n${test_output}")
        endif()
    elseif(NOT prompt_position EQUAL -1)
        message(FATAL_ERROR "${mode}: an automatic, disabled, or empty prompt was emitted\n${test_output}")
    endif()

    if(mode STREQUAL "always" OR mode STREQUAL "alpha")
        if(colored_prompt_position EQUAL -1)
            message(FATAL_ERROR "Forced prompt coloring or its reset is missing\n${test_output}")
        endif()
    elseif(NOT colored_prompt_position EQUAL -1)
        message(FATAL_ERROR "${mode}: unexpected prompt color\n${test_output}")
    endif()

    if(mode STREQUAL "always" OR mode STREQUAL "empty" OR mode STREQUAL "alpha")
        string(FIND "${test_output}" "quit - stop the REPL\n${escape}[0m" help_reset_position)

        if(colored_help_position EQUAL -1 OR help_reset_position EQUAL -1)
            message(FATAL_ERROR "${mode}: help coloring or its reset is missing\n${test_output}")
        endif()
    elseif(NOT colored_help_position EQUAL -1)
        message(FATAL_ERROR "${mode}: unexpected help color\n${test_output}")
    endif()

    if(mode STREQUAL "always" OR mode STREQUAL "empty" OR mode STREQUAL "slots" OR mode STREQUAL "alpha")
        if(colored_error_position EQUAL -1 OR error_reset_position EQUAL -1)
            message(FATAL_ERROR "${mode}: error coloring or its reset is missing\n${test_errors}")
        endif()
    else()
        string(FIND "${test_output}${test_errors}" "${escape}" escape_position)

        if(NOT escape_position EQUAL -1)
            message(FATAL_ERROR "${mode}: ANSI escapes leaked into plain output\n${test_output}\n${test_errors}")
        endif()
    endif()

    string(REGEX MATCHALL "Unknown command" unknown_commands "${test_errors}")
    list(LENGTH unknown_commands unknown_count)

    if(mode STREQUAL "disabled")
        if(NOT test_output STREQUAL "" OR NOT unknown_count EQUAL 3)
            message(FATAL_ERROR "Disabled built-ins were still active\n${test_output}\n${test_errors}")
        endif()
    elseif(NOT unknown_count EQUAL 1)
        message(FATAL_ERROR "${mode}: configured built-ins did not dispatch correctly\n${test_errors}")
    endif()
endforeach()
