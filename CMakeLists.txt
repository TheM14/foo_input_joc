cmake_minimum_required(VERSION 3.21)
project(foo_input_joc_playback LANGUAGES CXX)

# The foobar2000 component and SDK keep their existing MSBuild entry point.
set(JOC_DEKOPHONY_SOURCE_DIR "" CACHE PATH "Local development override for the Dekophony source tree")
if(JOC_DEKOPHONY_SOURCE_DIR)
    set(dekophony "${JOC_DEKOPHONY_SOURCE_DIR}")
    message(STATUS "Using local Dekophony sources at ${dekophony}")
else()
    set(dekophony "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dekophony")
endif()
if(NOT EXISTS "${dekophony}/cmake/DekophonyNative.cmake")
    message(FATAL_ERROR "Missing Dekophony sources. Run git submodule update --init -- third_party/dekophony")
endif()

# Read the gitlink directly so a dependency upgrade has just one lock to change.
if(NOT JOC_DEKOPHONY_SOURCE_DIR)
    find_package(Git REQUIRED)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD:third_party/dekophony
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE pinned OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${GIT_EXECUTABLE}" --no-optional-locks status --porcelain
        WORKING_DIRECTORY "${dekophony}" OUTPUT_VARIABLE changes COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
        WORKING_DIRECTORY "${dekophony}"
        OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    if(NOT revision STREQUAL pinned OR changes)
        message(FATAL_ERROR "Expected a clean Dekophony submodule at ${pinned}. Check git submodule status.")
    endif()
    message(STATUS "Dekophony gitlink ${pinned}")
endif()

include(cmake/DekophonyPlayback.cmake)

enable_testing()
add_executable(playback_link_test tests/playback_link_test.cpp)
dekophony_native_settings(playback_link_test)
target_link_libraries(playback_link_test PRIVATE dekophony_stream_static)
add_test(NAME playback_link_test COMMAND playback_link_test)

option(JOC_COMPONENT_TESTS "Build the Windows component test tools" OFF)
if(JOC_COMPONENT_TESTS)
    add_subdirectory(tests)
endif()
