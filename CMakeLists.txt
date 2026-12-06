cmake_minimum_required(VERSION 3.24)
project(SmartCGPro VERSION 0.1.0 LANGUAGES CXX)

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
  add_subdirectory(render)
  add_subdirectory(outputs)
  add_subdirectory(engine)
  add_subdirectory(guard)
  add_subdirectory(studio)
endif()
