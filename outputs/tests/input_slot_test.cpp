#include <doctest/doctest.h>

#include "input_slot.h"

using namespace smartcg;

TEST_CASE("entrada SDI: sem frame nada se copia") {
  InputSlot slot;
  SdiInputFrame frame;
  CHECK_FALSE(slot.copyLatest(frame, 0));
  CHECK(slot.sequence() == 0);
}

TEST_CASE("entrada SDI: copia só o que é mais novo que o último visto") {
  InputSlot slot;
  slot.publish(2, 1, [](std::uint8_t* dst) { for (int i = 0; i < 8; i++) dst[i] = static_cast<std::uint8_t>(i); });
  SdiInputFrame frame;
  REQUIRE(slot.copyLatest(frame, 0));
  CHECK(frame.width == 2);
  CHECK(frame.height == 1);
  CHECK(frame.sequence == 1);
  REQUIRE(frame.bgra.size() == 8);
  CHECK(frame.bgra[7] == 7);
  CHECK_FALSE(slot.copyLatest(frame, frame.sequence));  // já viu este

  slot.publish(1, 1, [](std::uint8_t* dst) { dst[0] = 9; dst[1] = 9; dst[2] = 9; dst[3] = 255; });
  REQUIRE(slot.copyLatest(frame, 1));
  CHECK(frame.sequence == 2);
  CHECK(frame.width == 1);
  CHECK(frame.bgra.size() == 4);   // mudou de tamanho: o formato da entrada pode mudar a meio
  CHECK(frame.bgra[0] == 9);
}

TEST_CASE("entrada SDI: um tamanho que não serve é ignorado") {
  InputSlot slot;
  slot.publish(0, 10, [](std::uint8_t*) { FAIL("não devia escrever"); });
  CHECK(slot.sequence() == 0);
}
