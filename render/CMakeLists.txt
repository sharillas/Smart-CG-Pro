include(${CMAKE_SOURCE_DIR}/cmake/CompileShaders.cmake)

add_library(smartcg_render STATIC
  src/compositor.cpp
  src/frame_readback.cpp
  src/gpu_device.cpp
  src/image_loader.cpp
  src/layer_preparer.cpp
  src/output_pass.cpp
  src/quad_drawer.cpp
  src/readback.cpp
  src/scene_renderer.cpp
  src/strings.cpp
  src/text_rasterizer.cpp
  src/texture.cpp
  src/video_playback.cpp
)
target_include_directories(smartcg_render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(smartcg_render PUBLIC smartcg_core d3d11 dxgi dxguid d2d1 dwrite windowscodecs ole32)

smartcg_compile_shader(smartcg_render shaders/output_ps.hlsl ps_4_0 g_output_ps)
smartcg_compile_shader(smartcg_render shaders/quad_vs.hlsl vs_4_0 g_quad_vs)
smartcg_compile_shader(smartcg_render shaders/rect_ps.hlsl ps_4_0 g_rect_ps)
smartcg_compile_shader(smartcg_render shaders/texture_ps.hlsl ps_4_0 g_texture_ps)
smartcg_compile_shader(smartcg_render shaders/video_ps.hlsl ps_4_0 g_video_ps)

add_executable(smartcg_render_tests
  tests/main.cpp
  tests/compositor_test.cpp
  tests/frame_readback_test.cpp
  tests/image_test.cpp
  tests/layer_preparer_test.cpp
  tests/output_pass_test.cpp
  tests/scene_renderer_test.cpp
  tests/text_test.cpp
  tests/video_test.cpp
)
target_link_libraries(smartcg_render_tests PRIVATE smartcg_render smartcg_test_support)
target_compile_definitions(smartcg_render_tests PRIVATE
  GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/golden"
  DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data"
  VIDEO_DATA_DIR="${CMAKE_SOURCE_DIR}/core/tests/data"
  ACTUAL_DIR="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME render COMMAND smartcg_render_tests)
