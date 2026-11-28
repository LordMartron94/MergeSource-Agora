cmake_minimum_required(VERSION 3.20)

project(Agora VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 90)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

file(GLOB_RECURSE agora_sources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
)

if(agora_sources)
    add_library(agora SHARED ${agora_sources})

    target_include_directories(agora PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

    if(TARGET MergeSource::Options)
        target_link_libraries(agora PRIVATE MergeSource::Options)
    endif()

    target_link_libraries(agora PUBLIC Nexus::Nexus Echo::Echo)
else()
    add_library(agora INTERFACE)

    target_include_directories(agora INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(agora INTERFACE Nexus::Nexus Echo::Echo)
endif()

add_library(Agora::Agora ALIAS agora)

if(BUILD_TESTING)
    add_executable(agora_repl_tests tests/a_repl_tests.c)

    target_link_libraries(agora_repl_tests PRIVATE MergeSource::Options Agora::Agora)

    add_test(NAME agora_repl_tests
        COMMAND "${CMAKE_COMMAND}"
            "-DTEST_EXECUTABLE=$<TARGET_FILE:agora_repl_tests>"
            "-DTEST_INPUT=${CMAKE_CURRENT_BINARY_DIR}/repl-input.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_repl_tests.cmake"
    )

    set_tests_properties(agora_repl_tests PROPERTIES TIMEOUT 15)

    add_executable(agora_repl_configuration_tests tests/a_repl_configuration_tests.c)

    target_link_libraries(agora_repl_configuration_tests PRIVATE MergeSource::Options Agora::Agora)

    add_test(NAME agora_repl_configuration_tests
        COMMAND "${CMAKE_COMMAND}"
            "-DTEST_EXECUTABLE=$<TARGET_FILE:agora_repl_configuration_tests>"
            "-DTEST_INPUT=${CMAKE_CURRENT_BINARY_DIR}/repl-configuration-input.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_repl_configuration_tests.cmake"
    )

    set_tests_properties(agora_repl_configuration_tests PROPERTIES TIMEOUT 15)

    add_executable(agora_color_tests tests/a_color_tests.c)

    target_link_libraries(agora_color_tests PRIVATE MergeSource::Options Agora::Agora)

    add_test(NAME agora_color_tests COMMAND agora_color_tests)

    add_executable(agora_repl_completion_tests tests/a_repl_completion_tests.c)

    target_link_libraries(agora_repl_completion_tests PRIVATE MergeSource::Options Agora::Agora)

    add_test(NAME agora_repl_completion_tests COMMAND agora_repl_completion_tests)

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_executable(agora_repl_terminal_tests tests/a_repl_terminal_tests.c)

        target_link_libraries(agora_repl_terminal_tests PRIVATE MergeSource::Options Agora::Agora)

        find_library(AGORA_TEST_UTIL_LIBRARY util)

        if(AGORA_TEST_UTIL_LIBRARY)
            target_link_libraries(agora_repl_terminal_tests PRIVATE "${AGORA_TEST_UTIL_LIBRARY}")
        endif()

        add_test(NAME agora_repl_terminal_tests COMMAND agora_repl_terminal_tests)

        set_tests_properties(agora_repl_terminal_tests PROPERTIES TIMEOUT 15)
    endif()
endif()
