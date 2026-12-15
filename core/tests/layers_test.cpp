#include <doctest/doctest.h>
#include <smartcg/core/layers.h>

#include "helpers.h"

using namespace smartcg;

TEST_CASE("ciclo de vida de uma camada") {
  auto scene = exampleScene();            // entrada e saída de 0,4 s
  LayerStack stack;
  CHECK(stack.count() == 20);
  stack.take(10, scene, {{"f0", "Ana"}});
  CHECK(stack.slots()[9].state == LayerState::In);
  stack.advance(0.2); CHECK(stack.slots()[9].t == doctest::Approx(0.2));
  stack.advance(0.25); CHECK(stack.slots()[9].state == LayerState::Hold);
  stack.out(10); CHECK(stack.slots()[9].state == LayerState::Out);
  stack.advance(0.4); CHECK(stack.slots()[9].state == LayerState::Empty);
  CHECK(stack.slots()[9].scene == nullptr);
}

TEST_CASE("tirar a meio da entrada começa a saída no ponto equivalente") {
  LayerStack stack; stack.take(3, exampleScene(), {});
  stack.advance(0.1);                     // 25% da entrada
  stack.out(3);
  CHECK(stack.slots()[2].t == doctest::Approx(0.3));   // (1 - 0,25) × 0,4
}

TEST_CASE("update muda campos e revisão sem reanimar; take numa camada ocupada recomeça") {
  LayerStack stack; stack.take(1, exampleScene(), {{"f0", "A"}}); stack.advance(1.0);
  auto rev = stack.slots()[0].revision;
  stack.update(1, {{"f0", "B"}});
  CHECK(stack.slots()[0].state == LayerState::Hold); CHECK(stack.slots()[0].fields.at("f0") == "B");
  CHECK(stack.slots()[0].revision > rev);
  stack.take(1, exampleScene(), {{"f0", "C"}}); CHECK(stack.slots()[0].state == LayerState::In);
}

TEST_CASE("restore, clear e limites") {
  LayerStack stack; stack.restore(20, exampleScene(), {});
  CHECK(stack.slots()[19].state == LayerState::Hold);
  stack.take(5, exampleScene(), {}); stack.clearAll();
  for (const auto& s : stack.slots()) CHECK(s.state == LayerState::Empty);
  CHECK_THROWS_AS(stack.take(0, exampleScene(), {}), std::out_of_range);
  CHECK_THROWS_AS(stack.out(21), std::out_of_range);
  stack.out(7); stack.update(7, {{"f0", "x"}});          // camada vazia: sem efeito, sem erro
}

TEST_CASE("cada camada sabe o seu número e as revisões nunca se repetem") {
  LayerStack stack(4);
  CHECK(stack.count() == 4); CHECK(stack.slots().size() == 4); CHECK(stack.slots()[3].layer == 4);
  stack.take(1, exampleScene(), {}); stack.take(2, exampleScene(), {});
  CHECK(stack.slots()[0].revision != stack.slots()[1].revision);
  auto rev = stack.slots()[0].revision; stack.clear(1); stack.take(1, exampleScene(), {});
  CHECK(stack.slots()[0].revision > rev);
  CHECK_THROWS_AS(stack.take(5, exampleScene(), {}), std::out_of_range);
  CHECK_THROWS_AS(stack.take(1, nullptr, {}), std::invalid_argument);
}

TEST_CASE("cena sem animações: entra já em permanência e sai de imediato") {
  auto still = std::make_shared<const Scene>(parseScene(sceneWith(R"("nodes":[{"id":"a","kind":"rect"}])")));
  LayerStack stack; stack.take(2, still, {}); stack.advance(0.02);
  CHECK(stack.slots()[1].state == LayerState::Hold);
  stack.out(2); stack.advance(0.02); CHECK(stack.slots()[1].state == LayerState::Empty);
}

TEST_CASE("update junta os campos novos aos que já estavam, em vez de os substituir") {
  LayerStack stack; stack.restore(10, exampleScene(), {{"f0", "João Ferreira"}, {"f1", "Realizador"}});
  stack.update(10, {{"f0", "Ana Sousa"}});
  CHECK(stack.slots()[9].fields.at("f0") == "Ana Sousa");
  CHECK(stack.slots()[9].fields.at("f1") == "Realizador");          // o cargo não volta ao texto da cena
  auto rev = stack.slots()[9].revision;
  stack.update(10, {});                                             // sem campos: nada muda, nem a revisão
  CHECK(stack.slots()[9].revision == rev); CHECK(stack.slots()[9].fields.size() == 2);
}

TEST_CASE("os recursos acompanham a camada e saem com ela") {
  LayerStack s; auto r1 = std::make_shared<LayerResources>(), r2 = std::make_shared<LayerResources>();
  s.take(3, exampleScene(), {}, r1);            CHECK(s.slots()[2].resources == r1);
  s.advance(10);                                 // chega a Hold
  s.update(3, {{"f0", "A"}}, r2);                CHECK(s.slots()[2].resources == r2);
  s.update(3, {{"f1", "B"}});                    CHECK(s.slots()[2].resources == r2);   // sem recursos novos, ficam os que estavam
  s.clear(3);                                    CHECK(s.slots()[2].resources == nullptr);
  CHECK(r1.use_count() == 1); CHECK(r2.use_count() == 1);
}

TEST_CASE("um update fora de In/Hold não troca os recursos") {
  LayerStack s; auto r1 = std::make_shared<LayerResources>(), r2 = std::make_shared<LayerResources>();
  s.take(3, exampleScene(), {}, r1); s.advance(10); s.out(3);
  s.update(3, {{"f0", "A"}}, r2);                CHECK(s.slots()[2].resources == r1);
}

TEST_CASE("os recursos saem quando a animação de saída acaba e quando outra cena entra") {
  LayerStack s; auto r1 = std::make_shared<LayerResources>(), r2 = std::make_shared<LayerResources>();
  s.restore(3, exampleScene(), {}, r1);          CHECK(s.slots()[2].resources == r1);
  s.take(3, exampleScene(), {}, r2);             CHECK(r1.use_count() == 1);
  s.advance(10); s.out(3); s.advance(10);        CHECK(s.slots()[2].state == LayerState::Empty);
  CHECK(r2.use_count() == 1);
}

TEST_CASE("age conta desde que a camada foi tomada e não recomeça a cada estado") {
  auto scene = exampleScene();            // entrada e saída de 0,4 s
  LayerStack stack;
  stack.take(4, scene, {});
  stack.advance(0.25); CHECK(stack.slots()[3].age == doctest::Approx(0.25));
  stack.advance(0.25); CHECK(stack.slots()[3].state == LayerState::Hold);
  CHECK(stack.slots()[3].t == 0);
  CHECK(stack.slots()[3].age == doctest::Approx(0.5));                 // o t recomeçou, o age não
  stack.advance(1.0); stack.out(4);
  CHECK(stack.slots()[3].age == doctest::Approx(1.5));                 // pôr a sair não o recomeça
  stack.advance(0.1); CHECK(stack.slots()[3].age == doctest::Approx(1.6));
  stack.take(4, scene, {}); CHECK(stack.slots()[3].age == 0);          // tomar de novo recomeça
  stack.restore(5, scene, {}); CHECK(stack.slots()[4].age == 0);
}
