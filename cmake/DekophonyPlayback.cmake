# Configure only the playback modules. Their EXCLUDE_FROM_ALL directories also
# define shared wrappers, but only the static implementations are dependencies.
set(DEKOPHONY_BUILD_TESTS OFF)
set(DEKOPHONY_BUILD_FRAMEWORK OFF)
find_package(Threads REQUIRED)
include("${dekophony}/cmake/DekophonyNative.cmake")

# Dekophony respects DEKOPHONY_STATIC in the core API only. Generate
# build-tree versions of the five module headers, preserving the calling
# convention, records and function declarations. Fail if the ABI glue changes.
function(joc_static_header module name)
    set(header "${dekophony}/module/${module}/include/dekophony_${name}.h")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${header}")
    file(READ "${header}" contents)
    string(TOUPPER "DEKOPHONY_${name}_API" macro)
    foreach(attribute dllimport dllexport)
        set(declaration "#define ${macro} __declspec(${attribute})")
        string(FIND "${contents}" "${declaration}" offset)
        if(offset EQUAL -1)
            message(FATAL_ERROR "Review the static declarations in ${header}. Missing ${declaration}")
        endif()
        string(REPLACE "${declaration}" "#define ${macro}" contents "${contents}")
    endforeach()
    file(CONFIGURE OUTPUT "${static_include}/dekophony_${name}.h" CONTENT "${contents}" @ONLY)
endfunction()

set(static_include "${CMAKE_CURRENT_BINARY_DIR}/static-include")
set(playback_modules
    eac3_decoder
    joc_rebuilder
    multichannel_pcm
    dolby_equal_power_speaker_renderer
    rosella_binaural_renderer)
foreach(module IN LISTS playback_modules)
    add_subdirectory("${dekophony}/module/${module}" "modules/${module}" EXCLUDE_FROM_ALL)
endforeach()

if(JOC_AC4AJOC_SOURCE_DIR)
    set(ajoc_module "${JOC_AC4AJOC_SOURCE_DIR}/module/ac4_ajoc_decoder")
    add_subdirectory("${ajoc_module}" modules/ac4_ajoc_decoder EXCLUDE_FROM_ALL)
    list(APPEND playback_modules ac4_ajoc_decoder)
    message(STATUS "AC-4 A-JOC enabled: ${ajoc_module}")
else()
    message(STATUS "AC-4 A-JOC disabled (set JOC_AC4AJOC_SOURCE_DIR to enable)")
endif()

add_library(dekophony_stream_static STATIC
    "${dekophony}/core/api/dekophony_api.cpp"
    "${dekophony}/core/api/dekophony_stream_api.cpp"
    "${dekophony}/core/stream/stream.cpp"
    "${dekophony}/core/foundation/status.cpp"
    "${dekophony}/core/joc_backend.cpp"
    "${dekophony}/core/speaker_backend.cpp"
    "${dekophony}/core/binaural_backend.cpp")

# Use the same C entry point sources as the corresponding DLL targets.
foreach(name eac3 joc multichannel_pcm equal_power rosella)
    get_target_property(dir dekophony_${name} SOURCE_DIR)
    get_target_property(wrapper dekophony_${name} SOURCES)
    if(NOT wrapper MATCHES "^src/[a-z_0-9]+_api\\.cpp$")
        message(FATAL_ERROR "Review the C wrapper sources for dekophony_${name}: ${wrapper}")
    endif()
    get_filename_component(module "${dir}" NAME)
    joc_static_header("${module}" "${name}")
    target_sources(dekophony_stream_static PRIVATE "${dir}/${wrapper}")
endforeach()

dekophony_native_settings(dekophony_stream_static)
target_compile_features(dekophony_stream_static PUBLIC cxx_std_20)
target_compile_definitions(dekophony_stream_static PUBLIC DEKOPHONY_STATIC PRIVATE EJOC_STATIC)
# The host uses the public C++ packet demuxer and incremental RawDecoder.
set(eac3_include "${dekophony}/module/eac3_decoder/include")
target_include_directories(dekophony_stream_static
    PUBLIC "${static_include}" "${dekophony}/include" "${eac3_include}"
    PRIVATE "${dekophony}/core" "${dekophony}/module/emdf/include")
# joc_rebuilder already embeds the EMDF/OAMD and syncframe reader objects.
target_link_libraries(dekophony_stream_static PRIVATE ${playback_modules} Threads::Threads)

if(JOC_AC4AJOC_SOURCE_DIR)
    target_sources(dekophony_stream_static PRIVATE "${PROJECT_SOURCE_DIR}/src/ajoc_input.cpp")
    target_compile_definitions(dekophony_stream_static PUBLIC JOC_WITH_AC4_AJOC)
    set(ajoc_define "JOC_WITH_AC4_AJOC;")
endif()

if(MSVC)
    # A static target's link dependencies are not packed into its .lib.
    # Give non-CMake consumers the same link set without /WHOLEARCHIVE.
    set(playback_libs "")
    foreach(target dekophony_stream_static ${playback_modules} ac4ims)
        set_target_properties(${target} PROPERTIES
            ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/lib")
        string(APPEND playback_libs "$(MSBuildThisFileDirectory)$<TARGET_FILE_NAME:${target}>;")
    endforeach()
    string(REPLACE "&" "&amp;" playback_includes "${static_include};${dekophony}/include;${eac3_include};${JOC_AC4IMS_SOURCE_DIR}/include")
    configure_file("${CMAKE_CURRENT_LIST_DIR}/DekophonyPlayback.props.in"
        "${CMAKE_CURRENT_BINARY_DIR}/DekophonyPlayback.props.in" @ONLY)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/lib/$<CONFIG>/DekophonyPlayback.props"
        INPUT "${CMAKE_CURRENT_BINARY_DIR}/DekophonyPlayback.props.in")
endif()
