configure_file(include/smartcg/core/version.h.in
  ${CMAKE_CURRENT_BINARY_DIR}/generated/smartcg/core/version.h @ONLY)

add_library(smartcg_core STATIC
  src/color.cpp
  src/command_line.cpp
  src/commands.cpp
  src/data.cpp
  src/easing.cpp
  src/fields.cpp
  src/hap.cpp
  src/http.cpp
  src/journal.cpp
  src/layers.cpp
  src/links.cpp
  src/osc.cpp
  src/media.cpp
  src/media_import.cpp
  src/monitor_frame.cpp
  src/mos.cpp
  src/mos_gateway.cpp
  src/mov.cpp
  src/playout_shadow.cpp
  src/pose.cpp
  src/preset_library.cpp
  src/project_store.cpp
  src/protocol.cpp
  src/restart_policy.cpp
  src/scope.cpp
  src/rosstalk.cpp
  src/rundown.cpp
  src/rundown_desk.cpp
  src/scene_json.cpp
  src/scene_store.cpp
  src/snappy.cpp
  src/tga.cpp
  src/track.cpp
  src/tsl.cpp
  src/version.cpp
  src/video_format.cpp
  src/video_source.cpp
  src/xml.cpp
  src/yuv.cpp
)
target_include_directories(smartcg_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_BINARY_DIR}/generated
)
target_link_libraries(smartcg_core PUBLIC smartcg_third_party)

# Ajudas dos testes, partilhadas com os testes das outras bibliotecas.
# O contador de alocações substitui operator new, por isso entra como fonte em cada executável de teste.
find_package(Threads REQUIRED)
add_library(smartcg_test_support INTERFACE)
target_include_directories(smartcg_test_support INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_sources(smartcg_test_support INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/tests/alloc_counter.cpp)
target_compile_definitions(smartcg_test_support INTERFACE EXEMPLOS_DIR="${CMAKE_SOURCE_DIR}/exemplos")
target_compile_definitions(smartcg_test_support INTERFACE BIBLIOTECA_DIR="${CMAKE_SOURCE_DIR}/biblioteca")
target_compile_definitions(smartcg_test_support INTERFACE TESTDATA_DIR="${CMAKE_SOURCE_DIR}/core/tests/data")
target_link_libraries(smartcg_test_support INTERFACE Threads::Threads)
if(MSVC)
  target_compile_definitions(smartcg_test_support INTERFACE _CRT_SECURE_NO_WARNINGS)
endif()

add_executable(smartcg_core_tests
  tests/main.cpp
  tests/color_test.cpp
  tests/command_line_test.cpp
  tests/scope_test.cpp
  tests/fields_test.cpp
  tests/hap_test.cpp
  tests/commands_test.cpp
  tests/data_test.cpp
  tests/http_test.cpp
  tests/journal_test.cpp
  tests/layers_test.cpp
  tests/links_test.cpp
  tests/monitor_frame_test.cpp
  tests/no_alloc_test.cpp
  tests/osc_test.cpp
  tests/playout_shadow_test.cpp
  tests/pose_test.cpp
  tests/preset_library_test.cpp
  tests/project_store_test.cpp
  tests/protocol_test.cpp
  tests/restart_policy_test.cpp
  tests/rundown_desk_test.cpp
  tests/mos_test.cpp
  tests/mos_gateway_test.cpp
  tests/rosstalk_test.cpp
  tests/rundown_test.cpp
  tests/tsl_test.cpp
  tests/stall_detector_test.cpp
  tests/scene_json_test.cpp
  tests/scene_store_test.cpp
  tests/snappy_test.cpp
  tests/tga_test.cpp
  tests/track_test.cpp
  tests/version_test.cpp
  tests/video_format_test.cpp
  tests/media_import_test.cpp
  tests/video_source_test.cpp
  tests/xml_test.cpp
  tests/yuv_test.cpp
)
target_link_libraries(smartcg_core_tests PRIVATE smartcg_core smartcg_test_support)
add_test(NAME core COMMAND smartcg_core_tests)
