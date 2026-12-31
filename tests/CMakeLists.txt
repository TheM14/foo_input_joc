# Link the test tools against the same renderer and host code as the component.
set(src "${PROJECT_SOURCE_DIR}/src")
add_library(joc_test_engine STATIC
    "${src}/ac4_input.cpp" "${src}/eac3_input.cpp"
    "${src}/container_scan.cpp" "${src}/eac3_scan.cpp" "${src}/joc_decode.cpp"
    "${src}/log.cpp" "${src}/pcm_source.cpp" "${src}/playback_stream.cpp")
dekophony_native_settings(joc_test_engine)
target_include_directories(joc_test_engine PUBLIC "${src}")
target_compile_definitions(joc_test_engine PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(joc_test_engine PUBLIC dekophony_stream_static ac4ims shell32)

add_custom_target(component_tests DEPENDS playback_link_test)
foreach(tool IN ITEMS container_scan_test log_rotation_test long_path_test scan_selftest
        prefs_layout_check scan_crosscheck render_harness layout_table_test channel_swap_test
        ui_text_fit_test native_input_test ac4_input_test)
    add_executable(${tool} "${tool}.cpp")
    dekophony_native_settings(${tool})
    target_link_libraries(${tool} PRIVATE joc_test_engine)
    set_target_properties(${tool} PROPERTIES RUNTIME_OUTPUT_DIRECTORY_RELEASE
        "${PROJECT_SOURCE_DIR}/build/tests-${CMAKE_VS_PLATFORM_NAME}")
    add_dependencies(component_tests ${tool})
endforeach()
target_sources(ui_text_fit_test PRIVATE "${src}/lang.cpp")

# Only register checks that need neither private media nor an interactive player.
foreach(tool IN ITEMS log_rotation_test long_path_test layout_table_test channel_swap_test native_input_test)
    add_test(NAME ${tool} COMMAND ${tool})
endforeach()
set_tests_properties(native_input_test PROPERTIES TIMEOUT 30)
# Both tests use fixed names under GetTempPathW. Keep x86 and x64 runs separate.
set_tests_properties(log_rotation_test long_path_test PROPERTIES
    ENVIRONMENT "TMP=${CMAKE_CURRENT_BINARY_DIR};TEMP=${CMAKE_CURRENT_BINARY_DIR}")

# Use the decoder's own synthetic packets, MP4 edit and headphone model.
add_executable(ac4_fixtures "${JOC_AC4IMS_SOURCE_DIR}/tests/media_tests.cpp")
dekophony_native_settings(ac4_fixtures)
target_link_libraries(ac4_fixtures PRIVATE ac4ims)
add_dependencies(component_tests ac4_fixtures)
add_test(NAME ac4_fixtures COMMAND ac4_fixtures ac4-data)
set_tests_properties(ac4_fixtures PROPERTIES FIXTURES_SETUP ac4_data)
add_test(NAME ac4_input_test COMMAND ac4_input_test ac4-data)
set_tests_properties(ac4_input_test PROPERTIES FIXTURES_REQUIRED ac4_data)

set(component "${PROJECT_SOURCE_DIR}/build/${CMAKE_VS_PLATFORM_NAME}/foo_input_joc.dll")
add_test(NAME ui_text_fit_test COMMAND ui_text_fit_test "${component}")
