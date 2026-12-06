add_library(smartcg_outputs STATIC
  src/clock.cpp
  src/display_output.cpp
  src/displays.cpp
  src/null_output.cpp
)
target_include_directories(smartcg_outputs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(smartcg_outputs PUBLIC smartcg_render user32 gdi32 winmm)

add_executable(smartcg_outputs_tests
  tests/main.cpp
  tests/display_output_test.cpp
  tests/null_output_test.cpp
)
target_link_libraries(smartcg_outputs_tests PRIVATE smartcg_outputs smartcg_test_support)
add_test(NAME outputs COMMAND smartcg_outputs_tests)
