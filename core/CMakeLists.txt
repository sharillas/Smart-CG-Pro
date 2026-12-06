configure_file(include/smartcg/core/version.h.in
  ${CMAKE_CURRENT_BINARY_DIR}/generated/smartcg/core/version.h @ONLY)

add_library(smartcg_core STATIC
  src/easing.cpp
  src/layers.cpp
  src/pose.cpp
  src/scene_json.cpp
  src/track.cpp
  src/version.cpp
)
target_include_directories(smartcg_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_BINARY_DIR}/generated
)
target_link_libraries(smartcg_core PUBLIC smartcg_third_party)

add_executable(smartcg_core_tests
  tests/main.cpp
  tests/layers_test.cpp
  tests/pose_test.cpp
  tests/scene_json_test.cpp
  tests/track_test.cpp
  tests/version_test.cpp
)
target_link_libraries(smartcg_core_tests PRIVATE smartcg_core)
target_compile_definitions(smartcg_core_tests PRIVATE EXEMPLOS_DIR="${CMAKE_SOURCE_DIR}/exemplos")
add_test(NAME core COMMAND smartcg_core_tests)
