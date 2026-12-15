# O Qt SVG (e o Qt Gui, de que ele precisa) só para desenhar imagens SVG em píxeis; o motor continua sem janelas.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Svg WebSockets)

# Tudo menos o main, para os testes poderem usar as classes diretamente.
add_library(smartcg_engine_lib STATIC
  src/control_server.cpp
  src/data_service.cpp
  src/engine_config.cpp
  src/frame_loop.cpp
  src/http_server.cpp
  src/input_service.cpp
  src/journal_writer.cpp
  src/links_service.cpp
  src/log.cpp
  src/media_service.cpp
  src/monitor_feed.cpp
  src/mos_service.cpp
  src/output_factory.cpp
  src/outputs_manager.cpp
  src/playout_director.cpp
  src/rundown_service.cpp
  src/scene_library.cpp
  src/svg_decoder.cpp
)
target_include_directories(smartcg_engine_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(smartcg_engine_lib PUBLIC smartcg_outputs Qt6::Core Qt6::Gui Qt6::Network Qt6::Svg Qt6::WebSockets)
# Sem as palavras-chave do Qt (signals, slots, emit): o núcleo tem métodos com esses nomes, como LayerStack::slots().
target_compile_definitions(smartcg_engine_lib PUBLIC QT_NO_KEYWORDS)

add_executable(smartcg-engine src/main.cpp)
target_link_libraries(smartcg-engine PRIVATE smartcg_engine_lib)
# A biblioteca de presets vai ao lado do motor, na pasta de build como na instalação. É um alvo à parte,
# que corre sempre: mudar um preset não relinka o motor.
add_custom_target(smartcg_biblioteca ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/biblioteca" "$<TARGET_FILE_DIR:smartcg-engine>/biblioteca"
  VERBATIM)
add_dependencies(smartcg_biblioteca smartcg-engine)

add_executable(smartcg_engine_tests
  tests/main.cpp
  tests/control_server_test.cpp
  tests/data_service_test.cpp
  tests/editor_api_test.cpp
  tests/engine_config_test.cpp
  tests/frame_loop_test.cpp
  tests/input_api_test.cpp
  tests/input_service_test.cpp
  tests/links_api_test.cpp
  tests/links_service_test.cpp
  tests/media_api_test.cpp
  tests/mos_api_test.cpp
  tests/output_factory_test.cpp
  tests/outputs_manager_test.cpp
  tests/playout_director_test.cpp
  tests/rundown_api_test.cpp
  tests/scene_library_test.cpp
  tests/svg_decoder_test.cpp
)
target_link_libraries(smartcg_engine_tests PRIVATE smartcg_engine_lib smartcg_test_support)
target_compile_definitions(smartcg_engine_tests PRIVATE ENGINE_EXE="$<TARGET_FILE:smartcg-engine>" ENGINE_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
add_dependencies(smartcg_engine_tests smartcg-engine)
add_test(NAME engine COMMAND smartcg_engine_tests)
