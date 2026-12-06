# A guarda: sem Qt, para ser pequena e não cair com o resto.
add_executable(smartcg-guard main.cpp)
target_link_libraries(smartcg-guard PRIVATE smartcg_core)

# Lança o motor só para dizer a versão: o texto passa pela guarda e ela sai com o código do motor.
add_test(NAME guard COMMAND smartcg-guard --engine $<TARGET_FILE:smartcg-engine> --log-dir ${CMAKE_CURRENT_BINARY_DIR}/registos -- --version)
# A guarda passa adiante o que o motor escreve: a versão do projeto.
string(REPLACE "." "\\." _version_regex "${CMAKE_PROJECT_VERSION}")
set_tests_properties(guard PROPERTIES PASS_REGULAR_EXPRESSION "${_version_regex}")
add_test(NAME guard_sem_argumentos COMMAND smartcg-guard)
set_tests_properties(guard_sem_argumentos PROPERTIES WILL_FAIL TRUE)
add_test(NAME guard_motor_inexistente COMMAND smartcg-guard --engine ${CMAKE_CURRENT_BINARY_DIR}/nao-existe.exe --log-dir ${CMAKE_CURRENT_BINARY_DIR}/registos --)
set_tests_properties(guard_motor_inexistente PROPERTIES WILL_FAIL TRUE)
