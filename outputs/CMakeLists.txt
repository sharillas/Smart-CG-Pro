add_library(smartcg_outputs STATIC
  src/clock.cpp
  src/display_output.cpp
  src/displays.cpp
  src/null_output.cpp
)
target_include_directories(smartcg_outputs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(smartcg_outputs PUBLIC smartcg_render user32 gdi32 winmm)

# Placas SDI: só com o SDK DeckLink à mão (cmake/DeckLink.cmake). Sem ele as funções existem e dizem que não há suporte.
if(SMARTCG_HAVE_DECKLINK)
  target_sources(smartcg_outputs PRIVATE
    src/decklink/decklink_devices.cpp
    src/decklink/decklink_input.cpp
    src/decklink/decklink_output.cpp
    src/decklink/frame_pool.cpp
    src/decklink/sdi_decklink.cpp
  )
  target_link_libraries(smartcg_outputs PUBLIC smartcg_decklink_api ole32 oleaut32)
  target_compile_definitions(smartcg_outputs PUBLIC SMARTCG_HAVE_DECKLINK=1)
else()
  target_sources(smartcg_outputs PRIVATE src/sdi_none.cpp)
endif()

add_executable(smartcg_outputs_tests
  tests/main.cpp
  tests/display_output_test.cpp
  tests/input_slot_test.cpp
  tests/null_output_test.cpp
  tests/sdi_test.cpp
)
target_link_libraries(smartcg_outputs_tests PRIVATE smartcg_outputs smartcg_test_support)
if(SMARTCG_HAVE_DECKLINK)
  # Os testes da saída DeckLink usam uma placa simulada (tests/fake_decklink.h) e as fontes internas.
  target_sources(smartcg_outputs_tests PRIVATE
    tests/decklink_devices_test.cpp
    tests/decklink_output_test.cpp
  )
endif()
target_include_directories(smartcg_outputs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
add_test(NAME outputs COMMAND smartcg_outputs_tests)
