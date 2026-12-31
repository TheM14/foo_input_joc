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

# Read the indexed gitlink, including a dependency update awaiting commit.
function(joc_check_submodule path)
    find_package(Git REQUIRED)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse ":${path}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE pinned OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${GIT_EXECUTABLE}" --no-optional-locks status --porcelain
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/${path}" OUTPUT_VARIABLE changes COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/${path}"
        OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    if(NOT revision STREQUAL pinned OR changes)
        message(FATAL_ERROR "Expected a clean ${path} at ${pinned}. Check git submodule status.")
    endif()
    message(STATUS "${path} gitlink ${pinned}")
endfunction()
if(NOT JOC_DEKOPHONY_SOURCE_DIR)
    joc_check_submodule(third_party/dekophony)
endif()

set(ims_default "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ac4-ims-deko")
set(JOC_AC4IMS_SOURCE_DIR "${ims_default}" CACHE PATH "AC-4 IMS decoder sources")
if(NOT EXISTS "${JOC_AC4IMS_SOURCE_DIR}/include/ac4ims/decoder.h")
    message(FATAL_ERROR "Missing AC-4 IMS sources. Run git submodule update --init -- third_party/ac4-ims-deko")
endif()
if(JOC_AC4IMS_SOURCE_DIR STREQUAL ims_default)
    joc_check_submodule(third_party/ac4-ims-deko)
else()
    message(STATUS "Using local IMS sources at ${JOC_AC4IMS_SOURCE_DIR}")
endif()

# Keep IMS on the component's static CRT and independent of system zlib.
function(joc_add_ac4ims)
    set(CMAKE_DISABLE_FIND_PACKAGE_ZLIB ON)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_subdirectory("${JOC_AC4IMS_SOURCE_DIR}" ac4ims EXCLUDE_FROM_ALL)
endfunction()
joc_add_ac4ims()

# The A-JOC release is a standalone module. Share our existing Dekophony
# targets instead of linking a second set of renderers or the export CLI.
set(ajoc_default "${CMAKE_CURRENT_SOURCE_DIR}/third_party/dekophony-ac4-decoder")
set(JOC_AC4AJOC_SOURCE_DIR "${ajoc_default}" CACHE PATH "A-JOC decoder source tree (empty disables A-JOC)")
if(JOC_AC4AJOC_SOURCE_DIR STREQUAL ajoc_default)
    if(NOT EXISTS "${ajoc_default}/module/ac4_ajoc_decoder/CMakeLists.txt")
        message(FATAL_ERROR "Run git submodule update --init -- third_party/dekophony-ac4-decoder")
    endif()
    joc_check_submodule(third_party/dekophony-ac4-decoder)
elseif(JOC_AC4AJOC_SOURCE_DIR)
    message(STATUS "Using local A-JOC sources at ${JOC_AC4AJOC_SOURCE_DIR}")
endif()

include(cmake/DekophonyPlayback.cmake)
add_custom_target(joc_playback DEPENDS dekophony_stream_static ac4ims)

enable_testing()
add_executable(playback_link_test tests/playback_link_test.cpp)
dekophony_native_settings(playback_link_test)
target_link_libraries(playback_link_test PRIVATE dekophony_stream_static ac4ims)
if(JOC_AC4AJOC_SOURCE_DIR)
    target_link_libraries(playback_link_test PRIVATE ac4_ajoc_decoder)
endif()
add_test(NAME playback_link_test COMMAND playback_link_test)

option(JOC_COMPONENT_TESTS "Build the Windows component test tools" OFF)
if(JOC_COMPONENT_TESTS)
    add_subdirectory(tests)
endif()
