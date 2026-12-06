# Compila um shader HLSL com o fxc do Windows SDK para um cabeçalho com os bytes.
#   smartcg_compile_shader(<alvo> <ficheiro.hlsl> <perfil> <nome da variável>)
# O cabeçalho fica em <pasta de build>/shaders/<ficheiro>.h e inclui-se como "shaders/<ficheiro>.h".

find_program(SMARTCG_FXC NAMES fxc
  HINTS "$ENV{WindowsSdkVerBinPath}/x64" "$ENV{WindowsSdkVerBinPath}x64" "$ENV{WindowsSdkBinPath}/x64"
  REQUIRED)

function(smartcg_compile_shader target source profile variable)
  get_filename_component(name ${source} NAME_WE)
  set(output_dir ${CMAKE_CURRENT_BINARY_DIR}/generated/shaders)
  set(output ${output_dir}/${name}.h)
  file(GLOB includes ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.hlsli)
  add_custom_command(
    OUTPUT ${output}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${output_dir}
    COMMAND ${SMARTCG_FXC} /nologo /T ${profile} /E main /O3 /Vn ${variable} /Fh ${output} ${CMAKE_CURRENT_SOURCE_DIR}/${source}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${source} ${includes}
    COMMENT "Shader ${source}"
    VERBATIM)
  target_sources(${target} PRIVATE ${output})
  target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
endfunction()
