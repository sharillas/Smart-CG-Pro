find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Network WebSockets Test)

enable_language(RC)  # para o ícone do executável

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Tudo menos o main, para os testes poderem usar as classes diretamente.
add_library(smartcg_studio_lib STATIC
  src/animation_presets.cpp src/animation_presets.h
  src/editor_page.cpp src/editor_page.h
  src/engine_client.cpp src/engine_client.h
  src/engine_launcher.cpp src/engine_launcher.h
  src/main_window.cpp src/main_window.h
  src/nav_icons.cpp src/nav_icons.h
  src/monitor_view.cpp src/monitor_view.h
  src/operate_page.cpp src/operate_page.h
  src/outputs_page.cpp src/outputs_page.h
  src/preset_dialog.cpp src/preset_dialog.h
  src/preset_preview.cpp src/preset_preview.h
  src/projects_dialog.cpp src/projects_dialog.h
  src/rundown_model.cpp src/rundown_model.h
  src/scene_document.cpp src/scene_document.h
  src/stage_view.cpp src/stage_view.h
  src/system_page.cpp src/system_page.h
  src/theme.cpp src/theme.h
)
target_include_directories(smartcg_studio_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(smartcg_studio_lib PUBLIC smartcg_core Qt6::Widgets Qt6::Network Qt6::WebSockets)
target_compile_definitions(smartcg_studio_lib PUBLIC QT_NO_KEYWORDS SMARTCG_SOURCE_EXEMPLOS="${CMAKE_SOURCE_DIR}/exemplos")

# O Studio: programa de janelas, sem consola.
add_executable(smartcg WIN32 src/main.cpp resources/studio.qrc resources/studio.rc)
target_link_libraries(smartcg PRIVATE smartcg_studio_lib)

# O motor a fingir dos testes usa o servidor HTTP do motor verdadeiro.
add_executable(smartcg_studio_tests tests/engine_client_test.cpp tests/fake_engine.h ${CMAKE_SOURCE_DIR}/engine/src/http_server.cpp)
target_include_directories(smartcg_studio_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)
target_link_libraries(smartcg_studio_tests PRIVATE smartcg_studio_lib Qt6::Test)
add_test(NAME studio COMMAND smartcg_studio_tests)

# As páginas precisam de janelas: correm sem ecrã, com a plataforma "offscreen" do Qt.
add_executable(smartcg_studio_page_tests tests/outputs_page_test.cpp tests/fake_engine.h ${CMAKE_SOURCE_DIR}/engine/src/http_server.cpp)
target_include_directories(smartcg_studio_page_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)
target_link_libraries(smartcg_studio_page_tests PRIVATE smartcg_studio_lib Qt6::Test)
add_test(NAME studio_paginas COMMAND smartcg_studio_page_tests -platform offscreen)

add_executable(smartcg_studio_operate_tests tests/operate_page_test.cpp tests/fake_engine.h ${CMAKE_SOURCE_DIR}/engine/src/http_server.cpp)
target_include_directories(smartcg_studio_operate_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)
target_link_libraries(smartcg_studio_operate_tests PRIVATE smartcg_studio_lib Qt6::Test)
add_test(NAME studio_operar COMMAND smartcg_studio_operate_tests -platform offscreen)

# O editor: as animações da lista, o documento com anular e refazer, e o palco.
add_executable(smartcg_studio_editor_tests tests/editor_test.cpp tests/fake_engine.h tests/run_tests.h ${CMAKE_SOURCE_DIR}/engine/src/http_server.cpp)
target_include_directories(smartcg_studio_editor_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)
target_link_libraries(smartcg_studio_editor_tests PRIVATE smartcg_studio_lib Qt6::Test)
target_compile_definitions(smartcg_studio_editor_tests PRIVATE SMARTCG_CORE_DATA="${CMAKE_SOURCE_DIR}/core/tests/data")
add_test(NAME studio_editor COMMAND smartcg_studio_editor_tests -platform offscreen)

# Os presets: as miniaturas desenhadas a partir da cena e o diálogo "Nova cena".
add_executable(smartcg_studio_preset_tests tests/preset_test.cpp)
target_link_libraries(smartcg_studio_preset_tests PRIVATE smartcg_studio_lib Qt6::Test)
target_compile_definitions(smartcg_studio_preset_tests PRIVATE SMARTCG_BIBLIOTECA="${CMAKE_SOURCE_DIR}/biblioteca")
add_test(NAME studio_presets COMMAND smartcg_studio_preset_tests -platform offscreen)

# A janela: a faixa de ícones da navegação e o estado do motor.
add_executable(smartcg_studio_window_tests tests/main_window_test.cpp tests/fake_engine.h ${CMAKE_SOURCE_DIR}/engine/src/http_server.cpp)
target_include_directories(smartcg_studio_window_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)
target_link_libraries(smartcg_studio_window_tests PRIVATE smartcg_studio_lib Qt6::Test)
add_test(NAME studio_janela COMMAND smartcg_studio_window_tests -platform offscreen)

# A página Sistema: o estado das ligações de fora e das fontes de dados.
add_executable(smartcg_studio_system_tests tests/system_page_test.cpp tests/fake_engine.h ${CMAKE_SOURCE_DIR}/engine/src/http_server.cpp)
target_include_directories(smartcg_studio_system_tests PRIVATE ${CMAKE_SOURCE_DIR}/engine/src)
target_link_libraries(smartcg_studio_system_tests PRIVATE smartcg_studio_lib Qt6::Test)
add_test(NAME studio_sistema COMMAND smartcg_studio_system_tests -platform offscreen)
