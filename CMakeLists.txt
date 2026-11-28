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
else()
    add_library(agora INTERFACE)

    target_include_directories(agora INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

add_library(Agora::Agora ALIAS agora)
