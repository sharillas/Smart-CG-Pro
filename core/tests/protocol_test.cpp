#include <doctest/doctest.h>
#include <smartcg/core/journal.h>
#include <smartcg/core/protocol.h>

#include "helpers.h"

using namespace smartcg;

TEST_CASE("playout: formas aceites") {
  auto p = parsePlayout(R"({"command":"play","scene":"oraculo","layer":12,"fields":{"f0":"Ana"}})", 20);
  CHECK(p.kind == PlayoutRequest::Kind::Play); CHECK(p.layer == 12); CHECK(p.fields.at("f0") == "Ana");
  CHECK(parsePlayout(R"({"command":"play","scene":"x","fields":[{"field":"f0","value":"B"}]})", 20).fields.at("f0") == "B");
  CHECK(parsePlayout(R"({"command":"play","scene":"x"})", 20).layer == 0);
  CHECK(parsePlayout(R"({"command":"stop","layer":3})", 20).kind == PlayoutRequest::Kind::Stop);
}

TEST_CASE("playout: update e valores que não são texto") {
  auto u = parsePlayout(R"({"command":"update","layer":7,"fields":{"golos":3,"ativo":true,"nota":null}})", 20);
  CHECK(u.kind == PlayoutRequest::Kind::Update); CHECK(u.layer == 7);
  CHECK(u.fields.at("golos") == "3"); CHECK(u.fields.at("ativo") == "true"); CHECK(u.fields.at("nota") == "");
}

TEST_CASE("playout: recusas com 400") {
  auto bad = [](const char* json) { try { parsePlayout(json, 20); FAIL("devia recusar"); } catch (const ProtocolError& e) { CHECK(e.status == 400); } };
  bad("isto não é json"); bad(R"({"command":"voar"})"); bad(R"({"command":"play"})");
  bad(R"({"command":"play","scene":"x","layer":21})"); bad(R"({"command":"stop"})");
  bad(R"({"command":"play","scene":"../x"})");        // o id da cena não pode ter / \ nem ..
  bad("[]"); bad(R"({"command":"play","scene":"x","layer":"dez"})"); bad(R"({"command":"play","scene":"x","layer":0})");
  bad(R"({"command":"play","scene":"x","fields":"texto"})"); bad(R"({"command":"play","scene":"x","fields":[{"valor":"sem campo"}]})");
  bad(R"({"command":"update","fields":{"f0":"A"}})"); bad(R"({"command":"play","scene":7})");
}

TEST_CASE("estado e diário") {
  LayerStack stack; stack.take(10, exampleScene(), {{"f0", "Ana"}}); stack.advance(1); stack.take(3, exampleScene(), {}); stack.out(3);
  auto infos = layerInfos(stack.slots()); REQUIRE(infos.size() == 2); CHECK(infos[1].state == "hold");
  auto entries = parseJournal(journalJson(stack.slots()));
  REQUIRE(entries.size() == 1); CHECK(entries[0].layer == 10); CHECK(entries[0].fields.at("f0") == "Ana");
  CHECK(parseJournal("lixo").empty());
  CHECK(statusJson({.version = "0.1.0", .width = 1920, .height = 1080, .maxLayers = 20}).find("\"Smart CG Pro\"") != std::string::npos);
}
