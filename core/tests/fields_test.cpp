#include <doctest/doctest.h>
#include <smartcg/core/fields.h>

#include <cstring>

using namespace smartcg;

TEST_CASE("copyRows: todas, pares, ímpares, e respeita os passos de linha") {
  // Origem: 4 linhas de 2 bytes com passo 3 (1 byte de enchimento). Destino com passo 4, cheio de 0xEE.
  const std::uint8_t src[12] = {1, 1, 9, 2, 2, 9, 3, 3, 9, 4, 4, 9};
  std::uint8_t dst[16];
  std::memset(dst, 0xEE, 16);
  copyRows(dst, 4, src, 3, 2, 4, 0);
  CHECK(dst[0] == 1); CHECK(dst[4] == 0xEE); CHECK(dst[8] == 3); CHECK(dst[12] == 0xEE); CHECK(dst[2] == 0xEE);
  copyRows(dst, 4, src, 3, 2, 4, 1);
  CHECK(dst[4] == 2); CHECK(dst[12] == 4); CHECK(dst[0] == 1); CHECK(dst[6] == 0xEE);
  std::memset(dst, 0, 16);
  copyRows(dst, 4, src, 3, 2, 4, -1);
  CHECK(dst[0] == 1); CHECK(dst[4] == 2); CHECK(dst[8] == 3); CHECK(dst[12] == 4); CHECK(dst[2] == 0);
}

TEST_CASE("copyRows com altura ímpar ou nula não passa do fim") {
  const std::uint8_t src[3] = {7, 8, 9};
  std::uint8_t dst[3] = {0, 0, 0};
  copyRows(dst, 1, src, 1, 1, 3, 1);   // só a linha 1
  CHECK(dst[0] == 0); CHECK(dst[1] == 8); CHECK(dst[2] == 0);
  copyRows(dst, 1, src, 1, 1, 3, 0);   // linhas 0 e 2
  CHECK(dst[0] == 7); CHECK(dst[2] == 9);
  copyRows(dst, 1, src, 1, 1, 0, -1);  // nada
  CHECK(dst[1] == 8);
}

TEST_CASE("nextScheduleIndex não agenda no passado") {
  CHECK(nextScheduleIndex(10, 5000, 1000) == 10);   // a placa vai no frame 5
  CHECK(nextScheduleIndex(10, 10000, 1000) == 11);  // a placa já vai no 10
  CHECK(nextScheduleIndex(10, 25500, 1000) == 26);
  CHECK(nextScheduleIndex(0, 0, 1001) == 1);        // no instante 0 o frame 0 já está a sair
  CHECK(nextScheduleIndex(4, -50, 1000) == 4);      // tempo negativo ou duração inválida: fica como está
  CHECK(nextScheduleIndex(4, 9000, 0) == 4);
}
