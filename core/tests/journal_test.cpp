#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <smartcg/core/journal.h>
#include <smartcg/core/protocol.h>

#include "helpers.h"

using namespace smartcg;

TEST_CASE("o diário guarda só o que está a entrar ou em permanência") {
  LayerStack stack;
  stack.take(1, exampleScene(), {{"f0", "A"}});                          // In
  stack.restore(2, exampleScene(), {{"f0", "B"}, {"f1", "C"}});          // Hold
  stack.restore(3, exampleScene(), {}); stack.out(3);                    // Out
  auto entries = parseJournal(journalJson(stack.slots()));
  REQUIRE(entries.size() == 2);
  CHECK(entries[0].layer == 1); CHECK(entries[0].scene == "oraculo-de-exemplo");
  CHECK(entries[1].layer == 2); CHECK(entries[1].fields.at("f1") == "C");
}

TEST_CASE("um diário estragado ou de outra forma nunca rebenta") {
  CHECK(parseJournal("").empty()); CHECK(parseJournal("{").empty()); CHECK(parseJournal("[1,2]").empty());
  CHECK(parseJournal(R"({"layers":"nada"})").empty());
  auto mixed = parseJournal(R"({"layers":[{"layer":4,"scene":"a","fields":{"f0":"x"}},{"layer":"mal"},{"scene":"sem camada"},{"layer":5,"scene":"../fora"},7]})");
  REQUIRE(mixed.size() == 1); CHECK(mixed[0].layer == 4);
}

TEST_CASE("o estado tem a forma publicada na API") {
  LayerStack stack; stack.restore(10, exampleScene(), {{"f0", "Ana"}});
  EngineStatus status{.version = "0.1.0", .width = 1920, .height = 1080, .maxLayers = 20, .fps = 50, .renderMs = 1.5,
                      .framesDelivered = 100, .framesDropped = 2, .layers = layerInfos(stack.slots()),
                      .outputs = {{"Ecrã 2", "fill", "ok"}}};
  auto j = nlohmann::json::parse(statusJson(status));
  CHECK(j["name"] == "Smart CG Pro"); CHECK(j["version"] == "0.1.0");
  CHECK(j["resolution"]["width"] == 1920); CHECK(j["resolution"]["height"] == 1080); CHECK(j["maxLayers"] == 20);
  CHECK(j["fps"] == 50); CHECK(j["renderMs"] == 1.5); CHECK(j["frames"]["delivered"] == 100); CHECK(j["frames"]["dropped"] == 2);
  CHECK(j["layers"][0]["layer"] == 10); CHECK(j["layers"][0]["scene"] == "oraculo-de-exemplo");
  CHECK(j["layers"][0]["state"] == "hold"); CHECK(j["layers"][0]["fields"]["f0"] == "Ana");
  CHECK(j["outputs"][0]["name"] == "Ecrã 2"); CHECK(j["outputs"][0]["content"] == "fill"); CHECK(j["outputs"][0]["status"] == "ok");
}
