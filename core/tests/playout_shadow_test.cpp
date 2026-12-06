#include <doctest/doctest.h>
#include <smartcg/core/playout_shadow.h>

#include "helpers.h"

using namespace smartcg;

TEST_CASE("dois updates a campos diferentes ficam os dois") {
  PlayoutShadow sh; sh.set(10, {exampleScene(), {{"f0", "Ana"}}, nullptr});
  auto a = sh.merged(10, {{"f1", "Realizadora"}});  sh.set(10, {exampleScene(), a, nullptr});
  auto b = sh.merged(10, {{"f0", "Rui"}});
  CHECK(b == FieldValues{{"f0", "Rui"}, {"f1", "Realizadora"}});
}

TEST_CASE("camada vazia, limpar e fora dos limites") {
  PlayoutShadow sh(20);  CHECK(sh.at(10) == nullptr);  CHECK(sh.at(0) == nullptr);  CHECK(sh.at(21) == nullptr);
  CHECK(sh.merged(10, {{"f0", "A"}}) == FieldValues{{"f0", "A"}});
  sh.set(10, {exampleScene(), {}, nullptr}); sh.set(99, {exampleScene(), {}, nullptr});
  REQUIRE(sh.at(10) != nullptr); CHECK(sh.at(10)->scene == exampleScene());
  sh.clear(10);  CHECK(sh.at(10) == nullptr);  sh.clear(99);
  sh.set(1, {exampleScene(), {}, nullptr}); sh.clearAll();  CHECK(sh.at(1) == nullptr);
}

TEST_CASE("uma entrada nova substitui os campos antigos por inteiro") {
  PlayoutShadow sh; sh.set(5, {exampleScene(), {{"f0", "A"}, {"f1", "B"}}, nullptr});
  sh.set(5, {exampleScene(), {{"f0", "C"}}, nullptr});
  CHECK(sh.merged(5, {}) == FieldValues{{"f0", "C"}});
}
