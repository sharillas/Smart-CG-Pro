#include <doctest/doctest.h>
#include <smartcg/core/commands.h>

#include <atomic>
#include <thread>

#include "helpers.h"

using namespace smartcg;

TEST_CASE("os comandos chegam por ordem") {
  CommandQueue q; std::vector<Command> got;
  q.push({Command::Type::Take, 10, exampleScene(), {{"f0", "A"}}}); q.push({Command::Type::Out, 10});
  q.drainInto(got); REQUIRE(got.size() == 2); CHECK(got[0].type == Command::Type::Take);
  q.drainInto(got); CHECK(got.empty());
}

TEST_CASE("rajada: a fila recusa o excesso em vez de crescer") {
  CommandQueue q(64); int accepted = 0;
  for (int i = 0; i < 200; i++) accepted += q.push({Command::Type::Out, 1}) ? 1 : 0;
  CHECK(accepted == 64);
  std::vector<Command> got; q.drainInto(got); CHECK(got.size() == 64);
  CHECK(q.push({Command::Type::Out, 1}));                 // depois de esvaziar volta a aceitar
}

TEST_CASE("dois fios a empurrar e um a esvaziar não perdem comandos aceites") {
  CommandQueue q(100000); std::atomic<int> pushed{0}; std::vector<Command> got; std::size_t total = 0;
  std::jthread a([&]{ for (int i = 0; i < 20000; i++) pushed += q.push({Command::Type::Out, 1}); });
  std::jthread b([&]{ for (int i = 0; i < 20000; i++) pushed += q.push({Command::Type::Out, 2}); });
  while (total < 40000) { q.drainInto(got); total += got.size(); }
  CHECK(total == 40000); CHECK(pushed == 40000);
}

TEST_CASE("apply ignora camadas inválidas") {
  LayerStack stack; CHECK_NOTHROW(apply(stack, {Command::Type::Take, 99, exampleScene(), {}}));
  CHECK_NOTHROW(apply(stack, {Command::Type::Take, 5, nullptr, {}}));
  for (const auto& s : stack.slots()) CHECK(s.state == LayerState::Empty);
}

TEST_CASE("apply executa cada tipo de comando") {
  LayerStack stack;
  apply(stack, {Command::Type::Take, 4, exampleScene(), {{"f0", "A"}}}); CHECK(stack.slots()[3].state == LayerState::In);
  apply(stack, {Command::Type::Update, 4, nullptr, {{"f0", "B"}}});      CHECK(stack.slots()[3].fields.at("f0") == "B");
  apply(stack, {Command::Type::Out, 4});                                  CHECK(stack.slots()[3].state == LayerState::Out);
  apply(stack, {Command::Type::Restore, 6, exampleScene(), {}});          CHECK(stack.slots()[5].state == LayerState::Hold);
  apply(stack, {Command::Type::Clear, 6});                                CHECK(stack.slots()[5].state == LayerState::Empty);
  apply(stack, {Command::Type::Restore, 7, exampleScene(), {}}); apply(stack, {Command::Type::ClearAll});
  for (const auto& s : stack.slots()) CHECK(s.state == LayerState::Empty);
}

TEST_CASE("apply entrega os recursos do comando à camada") {
  LayerStack s; auto r = std::make_shared<LayerResources>();
  Command c{Command::Type::Take, 4, exampleScene(), {{"f0", "X"}}, r};
  apply(s, std::move(c));  CHECK(s.slots()[3].resources == r);  CHECK(s.slots()[3].fields.at("f0") == "X");
  CHECK(r.use_count() == 2);                     // o comando já não o segura: foi movido para a camada
}

TEST_CASE("os comandos da antevisão e do editor não mexem nas camadas do programa") {
  LayerStack stack;
  stack.restore(10, exampleScene(), {{"f0", "A"}});
  const std::uint64_t revision = stack.slots()[9].revision;
  apply(stack, {Command::Type::Preview, 10, exampleScene(), {{"f0", "B"}}});
  apply(stack, {Command::Type::Preview});
  apply(stack, {Command::Type::Editor, 2, exampleScene(), {{"f0", "C"}}, nullptr, 0.3});
  apply(stack, {Command::Type::Editor});
  CHECK(stack.slots()[9].state == LayerState::Hold); CHECK(stack.slots()[9].revision == revision); CHECK(stack.slots()[9].fields.at("f0") == "A");
  for (int i = 0; i < 20; i++) if (i != 9) CHECK(stack.slots()[static_cast<std::size_t>(i)].state == LayerState::Empty);
}
