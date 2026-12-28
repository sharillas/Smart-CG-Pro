cmake_minimum_required(VERSION 3.24)
project(SmartCGPro VERSION 0.10.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Fora do Windows só se compila o núcleo.
if(WIN32)
  set(_core_only_default OFF)
else()
  set(_core_only_default ON)
endif()
option(SMARTCG_CORE_ONLY "Compilar apenas a biblioteca core e os seus testes" ${_core_only_default})

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
else()
  add_compile_options(-Wall -Wextra)
endif()

# Bibliotecas de terceiros, só cabeçalhos.
add_library(smartcg_third_party INTERFACE)
target_include_directories(smartcg_third_party SYSTEM INTERFACE ${CMAKE_SOURCE_DIR}/third_party)

enable_testing()

add_subdirectory(core)

if(NOT SMARTCG_CORE_ONLY)
  include(cmake/DeckLink.cmake)
  add_subdirectory(render)
  add_subdirectory(outputs)
  add_subdirectory(engine)
  add_subdirectory(guard)
  add_subdirectory(studio)

  # Testes de ponta a ponta: os programas inteiros, comandados de fora como o operador os usa.
  set(_powershell powershell -NoProfile -ExecutionPolicy Bypass -File)
  add_test(NAME e2e_oraculo COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/oraculo.ps1
    -Engine $<TARGET_FILE:smartcg-engine> -Exemplos ${CMAKE_SOURCE_DIR}/exemplos)
  add_test(NAME e2e_restauro COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/restauro.ps1
    -Engine $<TARGET_FILE:smartcg-engine> -Guard $<TARGET_FILE:smartcg-guard> -Exemplos ${CMAKE_SOURCE_DIR}/exemplos)
  add_test(NAME e2e_alinhamento COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/alinhamento.ps1
    -Engine $<TARGET_FILE:smartcg-engine> -Guard $<TARGET_FILE:smartcg-guard> -Exemplos ${CMAKE_SOURCE_DIR}/exemplos)
  add_test(NAME e2e_editor COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/editor.ps1
    -Engine $<TARGET_FILE:smartcg-engine> -Exemplos ${CMAKE_SOURCE_DIR}/exemplos)
  add_test(NAME e2e_svg COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/svg.ps1
    -Engine $<TARGET_FILE:smartcg-engine> -Exemplos ${CMAKE_SOURCE_DIR}/exemplos)
  add_test(NAME e2e_ligacoes COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/ligacoes.ps1
    -Engine $<TARGET_FILE:smartcg-engine> -Exemplos ${CMAKE_SOURCE_DIR}/exemplos)
  add_test(NAME e2e_video COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/video.ps1
    -Engine $<TARGET_FILE:smartcg-engine> -Sequencia ${CMAKE_SOURCE_DIR}/render/tests/data/seq)
  add_test(NAME e2e_cor COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/cor.ps1
    -Engine $<TARGET_FILE:smartcg-engine>)
  add_test(NAME e2e_mos COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/mos.ps1
    -Engine $<TARGET_FILE:smartcg-engine> -Exemplos ${CMAKE_SOURCE_DIR}/exemplos)
  # A pasta bin do Qt (Qt6_DIR é .../lib/cmake/Qt6).
  get_filename_component(SMARTCG_QT_BIN "${Qt6_DIR}/../../../bin" ABSOLUTE)
  # O ctest corre-os a partir de qualquer consola: o Qt vai no PATH do teste, para o motor nunca arrancar sem DLL.
  set_tests_properties(e2e_oraculo e2e_restauro e2e_alinhamento e2e_editor e2e_svg e2e_ligacoes e2e_video e2e_cor e2e_mos PROPERTIES
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${SMARTCG_QT_BIN}")
  find_program(NODE_EXECUTABLE node)
  if(NODE_EXECUTABLE)
    add_test(NAME illustrator_script COMMAND ${NODE_EXECUTABLE} --test
      ${CMAKE_SOURCE_DIR}/ferramentas/illustrator/testes/exportar.test.js
      ${CMAKE_SOURCE_DIR}/ferramentas/illustrator/testes/es3.test.js)
    # O módulo do Companion: as ações, os feedbacks e o cliente da API, contra um motor de brincar (precisa do Node 22).
    set(_companion ${CMAKE_SOURCE_DIR}/ferramentas/companion-module-smartcg)
    add_test(NAME companion_module COMMAND ${NODE_EXECUTABLE} --test --test-timeout=15000
      ${_companion}/test/model.test.js ${_companion}/test/api.test.js ${_companion}/test/actions.test.js ${_companion}/test/modulo.test.js)
    add_test(NAME e2e_illustrator COMMAND ${_powershell} ${CMAKE_SOURCE_DIR}/tests/e2e/illustrator.ps1
      -Engine $<TARGET_FILE:smartcg-engine> -Exemplos ${CMAKE_SOURCE_DIR}/exemplos -Node ${NODE_EXECUTABLE})
    set_tests_properties(e2e_illustrator PROPERTIES
      ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${SMARTCG_QT_BIN}")
  else()
    message(STATUS "node não encontrado: os testes do script do Illustrator ficam de fora")
  endif()
endif()
