#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <smartcg/core/data.h>
#include <smartcg/core/rundown_desk.h>

#include <fstream>
#include <functional>

#include "temp_dir.h"

using namespace smartcg;
using json = nlohmann::json;

namespace {

// O motor a fingir: regista o que lhe pedem e responde o que o teste mandar.
struct FakePort : PlayoutPort {
  std::vector<std::string> calls;
  std::map<std::string, SceneFacts> scenes{
      {"oraculo", {.exists = true, .name = "Oráculo", .defaultLayer = 10, .fields = {{"f0", "Nome"}, {"f1", "Cargo"}}}},
      {"marcador", {.exists = true, .name = "Marcador", .defaultLayer = 12, .fields = {{"f0", "0"}}}},
      {"partida", {.exists = true, .name = "Partida", .error = "falta a imagem logo.png", .defaultLayer = 5}},
  };
  Result playResult{}, previewResult{}, clearResult{}, updateResult{};
  FieldValues lastFields;

  Result play(const std::string& scene, int layer, const FieldValues& fields) override {
    if (playResult.status != 200) return playResult;
    calls.push_back("play " + scene + " " + std::to_string(layer));
    lastFields = fields;
    return {};
  }
  Result update(int layer, const FieldValues& fields) override {
    calls.push_back("update " + std::to_string(layer));
    lastFields = fields;
    return updateResult;
  }
  Result stop(int layer) override {
    calls.push_back("stop " + std::to_string(layer));
    return {};
  }
  Result clearAll() override {
    calls.push_back("clearAll");
    return clearResult;
  }
  Result preview(const std::string& scene, const FieldValues& fields) override {
    calls.push_back("preview " + scene + (fields.count("f0") ? " " + fields.at("f0") : ""));
    return previewResult;
  }
  SceneFacts sceneFacts(const std::string& scene) override {
    const auto it = scenes.find(scene);
    return it == scenes.end() ? SceneFacts{} : it->second;
  }
  int count(const std::string& prefix) const {
    return static_cast<int>(std::count_if(calls.begin(), calls.end(), [&](const std::string& c) { return c.rfind(prefix, 0) == 0; }));
  }
};

// Uma mesa já arrancada numa pasta de trabalho vazia.
struct Table {
  TempDir w;
  ProjectStore store{w.dir};
  FakePort port;
  DataStore data;
  RundownDesk desk{store, port, 20};
  double now = 100;

  Table() {
    desk.setData(&data);
    desk.start("", {}, now);
  }
  json cmd(const json& body) { return json::parse(desk.command(body.dump(), now)); }
  json projects(const json& body) { return json::parse(desk.projectsCommand(body.dump(), now)); }
  int status(const json& body) {
    try { desk.command(body.dump(), now); } catch (const RundownError& e) { return e.status(); }
    return 200;
  }
  int projectsStatus(const json& body) {
    try { desk.projectsCommand(body.dump(), now); } catch (const RundownError& e) { return e.status(); }
    return 200;
  }
  json state() { return json::parse(desk.json(now)); }
  std::string add(const std::string& scene, const std::string& f0 = "") {
    const std::string id = cmd({{"command", "add"}, {"scene", scene}})["item"];
    if (!f0.empty()) cmd({{"command", "edit"}, {"item", id}, {"fields", {{"f0", f0}}}});
    return id;
  }
  // Três oráculos na camada 10 (Ana, Bruno, Carla), com a antevisão no primeiro.
  void three() {
    add("oraculo", "Ana"); add("oraculo", "Bruno"); add("oraculo", "Carla");
    cmd({{"command", "cursor"}, {"item", "i1"}});
    port.calls.clear();
  }
  std::string statusOf(const std::string& item) {
    const json s = state();
    for (const auto& j : s["items"]) if (j["id"] == item) return j["status"];
    return "?";
  }
  // O estado do motor com estas camadas (camada, cena, estado).
  void seen(std::vector<LayerInfo> layers, double after = 1.0) { now += after; desk.tick(layers, now); }
};

LayerInfo layer(int n, const std::string& scene, const std::string& state = "hold") { return {n, scene, state, {}}; }

}  // namespace

TEST_CASE("numa pasta de trabalho nova a mesa cria o projeto Evento com um alinhamento vazio") {
  Table t;
  const json s = t.state();
  CHECK(s["project"]["name"] == "Evento"); CHECK(s["rundown"]["id"] == "alinhamento"); CHECK(s["items"].empty());
  CHECK(s["cursor"] == ""); CHECK(s["lastTaken"] == ""); CHECK(s["onAir"].empty()); CHECK(s["canUndo"] == false);
  CHECK(t.store.list().size() == 1);
}

TEST_CASE("um item novo traz os textos e a camada da cena, fica na antevisão e é gravado") {
  Table t;
  const json r = t.cmd({{"command", "add"}, {"scene", "marcador"}});
  CHECK(r["ok"] == true); CHECK(r["item"] == "i1");
  const json s = t.state();
  REQUIRE(s["items"].size() == 1);
  CHECK(s["items"][0]["layer"] == 12); CHECK(s["items"][0]["fields"]["f0"] == "0"); CHECK(s["items"][0]["sceneName"] == "Marcador");
  CHECK(s["items"][0]["title"] == "0"); CHECK(s["items"][0]["status"] == ""); CHECK(s["items"][0]["problem"] == "");
  CHECK(s["cursor"] == "i1");
  CHECK(t.port.calls.back() == "preview marcador 0");
  CHECK(t.store.load("evento", "alinhamento").items.size() == 1);
}

TEST_CASE("um item novo entra a seguir ao indicado e aceita valores próprios") {
  Table t; t.three();
  const json r = t.cmd({{"command", "add"}, {"scene", "oraculo"}, {"after", "i1"}, {"fields", {{"f0", "Xavier"}}}, {"layer", 7}, {"key", "F4"}, {"duration", 5}, {"name", "Convidado"}});
  const json s = t.state();
  CHECK(s["items"][1]["id"] == r["item"]); CHECK(s["items"][1]["fields"]["f0"] == "Xavier"); CHECK(s["items"][1]["fields"]["f1"] == "Cargo");
  CHECK(s["items"][1]["layer"] == 7); CHECK(s["items"][1]["key"] == "F4"); CHECK(s["items"][1]["duration"] == 5); CHECK(s["items"][1]["title"] == "Convidado");
}

TEST_CASE("não se acrescenta um item de uma cena que não existe") {
  Table t;
  CHECK(t.status({{"command", "add"}, {"scene", "inventada"}}) == 404);
  CHECK(t.state()["items"].empty());
}

TEST_CASE("pôr no ar leva o item da antevisão e passa a antevisão ao seguinte") {
  Table t; t.three();
  t.cmd({{"command", "take"}});
  CHECK(t.port.calls[0] == "play oraculo 10"); CHECK(t.port.lastFields.at("f0") == "Ana");
  json s = t.state();
  CHECK(s["cursor"] == "i2"); CHECK(s["lastTaken"] == "i1"); CHECK(t.statusOf("i1") == "onair");
  REQUIRE(s["onAir"].size() == 1); CHECK(s["onAir"][0]["layer"] == 10); CHECK(s["onAir"][0]["item"] == "i1");
  CHECK(t.port.calls.back() == "preview oraculo Bruno");
}

TEST_CASE("depois do último item a antevisão fica vazia e pôr no ar não faz nada") {
  Table t; t.three();
  t.cmd({{"command", "take"}}); t.cmd({{"command", "take"}}); t.cmd({{"command", "take"}});
  CHECK(t.state()["cursor"] == ""); CHECK(t.port.calls.back() == "preview ");
  const int plays = t.port.count("play");
  CHECK(t.status({{"command", "take"}}) == 409);
  CHECK(t.port.count("play") == plays);
}

TEST_CASE("na mesma camada o item novo substitui o anterior") {
  Table t; t.three();
  t.cmd({{"command", "take"}}); t.cmd({{"command", "take"}});
  CHECK(t.statusOf("i1") == ""); CHECK(t.statusOf("i2") == "onair"); CHECK(t.state()["onAir"].size() == 1);
}

TEST_CASE("um item que não consegue entrar não muda nada e diz porquê") {
  Table t; t.three();
  t.port.playResult = {422, "falta a imagem logo.png"};
  try { t.desk.command(R"({"command":"take"})", t.now); FAIL("devia ter sido recusado"); }
  catch (const RundownError& e) { CHECK(e.status() == 422); CHECK(std::string(e.what()) == "falta a imagem logo.png"); }
  const json s = t.state();
  CHECK(s["cursor"] == "i1"); CHECK(s["lastTaken"] == ""); CHECK(s["onAir"].empty());
}

TEST_CASE("pôr no ar um item indicado não mexe na antevisão") {
  Table t; t.three();
  t.cmd({{"command", "take"}, {"item", "i3"}});
  CHECK(t.state()["cursor"] == "i1"); CHECK(t.statusOf("i3") == "onair"); CHECK(t.port.count("preview") == 0);
  CHECK(t.status({{"command", "take"}, {"item", "i9"}}) == 404);
}

TEST_CASE("tirar do ar sem dizer qual tira o último que entrou, e só esse") {
  Table t; t.three();
  t.cmd({{"command", "edit"}, {"item", "i2"}, {"layer", 11}});
  t.cmd({{"command", "take"}}); t.cmd({{"command", "take"}});   // Ana na 10, Bruno na 11
  t.port.calls.clear();
  t.cmd({{"command", "out"}});
  CHECK(t.port.calls == std::vector<std::string>{"stop 11"});
  CHECK(t.statusOf("i2") == "leaving"); CHECK(t.statusOf("i1") == "onair");
  t.seen({layer(10, "oraculo")});                                 // o Bruno acabou de sair
  CHECK(t.statusOf("i2") == "");
  CHECK(t.status({{"command", "out"}}) == 409);                   // não vai buscar a Ana
  CHECK(t.port.count("stop") == 1);
}

TEST_CASE("tirar do ar um item indicado") {
  Table t; t.three();
  t.cmd({{"command", "take"}});
  t.cmd({{"command", "out"}, {"item", "i1"}});
  CHECK(t.port.calls.back() == "stop 10");
  CHECK(t.status({{"command", "out"}, {"item", "i2"}}) == 409);   // não está no ar
}

TEST_CASE("a tecla de um item põe-no no ar e, à segunda, tira-o; a antevisão não muda") {
  Table t; t.three();
  const std::string placar = t.add("marcador");
  t.cmd({{"command", "cursor"}, {"item", "i1"}});
  t.port.calls.clear();
  t.cmd({{"command", "toggle"}, {"item", placar}});
  CHECK(t.port.calls == std::vector<std::string>{"play marcador 12"}); CHECK(t.state()["cursor"] == "i1");
  t.seen({layer(12, "marcador")});
  t.cmd({{"command", "toggle"}, {"item", placar}});
  CHECK(t.port.calls.back() == "stop 12"); CHECK(t.statusOf(placar) == "leaving");
  t.cmd({{"command", "toggle"}, {"item", placar}});                // ainda a sair: volta a entrar
  CHECK(t.port.calls.back() == "play marcador 12"); CHECK(t.statusOf(placar) == "onair");
}

TEST_CASE("um item deixa de estar no ar quando a camada fica vazia, mas não antes de o motor o mostrar") {
  Table t; t.three();
  t.cmd({{"command", "take"}});
  t.seen({}, 0.1);                               // o estado ainda é o de antes de o item entrar
  CHECK(t.statusOf("i1") == "onair");
  t.seen({layer(10, "oraculo", "in")}, 0.1);
  t.seen({layer(10, "oraculo", "hold")}, 1.0);
  CHECK(t.statusOf("i1") == "onair");
  t.seen({layer(10, "oraculo", "out")}, 1.0);    // tirado pela API
  CHECK(t.statusOf("i1") == "leaving");
  t.seen({}, 1.0);
  CHECK(t.statusOf("i1") == ""); CHECK(t.state()["onAir"].empty());
}

TEST_CASE("se outra cena aparecer na camada, o item já não está no ar") {
  Table t; t.three();
  t.cmd({{"command", "take"}});
  t.seen({layer(10, "marcador")});
  CHECK(t.statusOf("i1") == "");
}

TEST_CASE("o que a API põe ou limpa por fora desliga os itens dessas camadas") {
  Table t; t.three();
  t.cmd({{"command", "edit"}, {"item", "i2"}, {"layer", 11}});
  t.cmd({{"command", "take"}}); t.cmd({{"command", "take"}});
  const auto before = t.desk.revision();
  t.desk.playedOutside(10);
  CHECK(t.statusOf("i1") == ""); CHECK(t.statusOf("i2") == "onair"); CHECK(t.desk.revision() > before);
  t.desk.clearedOutside();
  CHECK(t.state()["onAir"].empty());
}

TEST_CASE("um item com tempo no ar sai sozinho, uma só vez") {
  Table t; t.three();
  t.cmd({{"command", "edit"}, {"item", "i1"}, {"duration", 4}});
  t.cmd({{"command", "take"}});
  t.port.calls.clear();
  t.seen({layer(10, "oraculo")}, 1.0);
  CHECK(t.state()["onAir"][0]["remainingMs"] == 3000); CHECK(t.port.count("stop") == 0);
  t.seen({layer(10, "oraculo")}, 3.5);
  CHECK(t.port.calls == std::vector<std::string>{"stop 10"}); CHECK(t.statusOf("i1") == "leaving");
  t.seen({layer(10, "oraculo", "out")}, 0.1);
  CHECK(t.port.count("stop") == 1);
  // Sem tempo no ar não há contagem.
  t.cmd({{"command", "take"}});
  CHECK(t.state()["onAir"][0]["remainingMs"] == nullptr);
}

TEST_CASE("um item tirado à mão antes do tempo não é tirado outra vez") {
  Table t; t.three();
  t.cmd({{"command", "edit"}, {"item", "i1"}, {"duration", 4}});
  t.cmd({{"command", "take"}}); t.cmd({{"command", "out"}});
  t.seen({layer(10, "oraculo", "out")}, 5.0);
  CHECK(t.port.count("stop") == 1);
}

TEST_CASE("editar um item que está no ar marca-o como alterado até se atualizar") {
  Table t; t.three();
  t.cmd({{"command", "take"}});
  CHECK(t.state()["items"][0]["dirty"] == false);
  t.cmd({{"command", "edit"}, {"item", "i1"}, {"fields", {{"f0", "Ana Sousa"}}}});
  CHECK(t.state()["items"][0]["dirty"] == true); CHECK(t.port.count("update") == 0);   // nada muda no ar sozinho
  t.cmd({{"command", "update"}, {"item", "i1"}});
  CHECK(t.port.calls.back() == "update 10"); CHECK(t.port.lastFields.at("f0") == "Ana Sousa");
  CHECK(t.state()["items"][0]["dirty"] == false);
  CHECK(t.status({{"command", "update"}, {"item", "i2"}}) == 409);
}

TEST_CASE("a antevisão acompanha o item escolhido e o que se escreve nele") {
  Table t; t.three();
  t.cmd({{"command", "cursor"}, {"item", "i3"}});
  CHECK(t.port.calls.back() == "preview oraculo Carla");
  t.cmd({{"command", "edit"}, {"item", "i3"}, {"fields", {{"f0", "Carla Dias"}}}});
  CHECK(t.port.calls.back() == "preview oraculo Carla Dias");
  const int previews = t.port.count("preview");
  t.cmd({{"command", "edit"}, {"item", "i1"}, {"fields", {{"f0", "Outra"}}}});    // não é o da antevisão
  t.cmd({{"command", "edit"}, {"item", "i3"}, {"key", "F2"}});                    // não muda o que se vê
  CHECK(t.port.count("preview") == previews);
  t.cmd({{"command", "cursor"}, {"item", ""}});
  CHECK(t.port.calls.back() == "preview "); CHECK(t.state()["cursor"] == "");
  CHECK(t.status({{"command", "cursor"}, {"item", "i9"}}) == 404);
}

TEST_CASE("uma antevisão que não se consegue fazer diz porquê, sem recusar o pedido") {
  Table t; t.three();
  t.port.previewResult = {422, "falta a imagem logo.png"};
  t.cmd({{"command", "cursor"}, {"item", "i2"}});
  CHECK(t.state()["previewError"] == "falta a imagem logo.png"); CHECK(t.state()["cursor"] == "i2");
  t.port.previewResult = {};
  t.cmd({{"command", "cursor"}, {"item", "i3"}});
  CHECK(t.state()["previewError"] == "");
}

TEST_CASE("uma antevisão que não se consegue fazer fica vazia, em vez de mostrar o item anterior") {
  Table t; t.three();
  t.port.previewResult = {422, "falta a imagem logo.png"};
  t.cmd({{"command", "cursor"}, {"item", "i2"}});
  REQUIRE(t.port.calls.size() >= 2);
  CHECK(t.port.calls[t.port.calls.size() - 2] == "preview oraculo Bruno");   // tentou
  CHECK(t.port.calls.back() == "preview ");                                     // e, como falhou, limpou
  CHECK(t.state()["previewError"] == "falta a imagem logo.png");
  // Voltar a pedir o mesmo não repete o trabalho.
  const std::size_t before = t.port.calls.size();
  t.cmd({{"command", "edit"}, {"item", "i2"}, {"key", "F3"}});
  CHECK(t.port.calls.size() == before);
}

TEST_CASE("gravar uma cena refaz a antevisão do item que a usa, e só essa") {
  Table t; t.three();
  t.add("marcador");
  t.cmd({{"command", "cursor"}, {"item", "i1"}});
  t.port.calls.clear();
  const auto before = t.desk.revision();
  t.desk.sceneChanged("marcador");                 // não é a da antevisão
  CHECK(t.port.count("preview") == 0);
  CHECK(t.desk.revision() > before);               // mas o alinhamento segue outra vez: o nome da cena pode ter mudado
  t.desk.sceneChanged("oraculo");
  CHECK(t.port.calls == std::vector<std::string>{"preview oraculo Ana"});
}

TEST_CASE("seguinte e anterior andam pela ordem do alinhamento") {
  Table t; t.three();
  t.cmd({{"command", "next"}}); CHECK(t.state()["cursor"] == "i2");
  t.cmd({{"command", "next"}}); t.cmd({{"command", "next"}}); CHECK(t.state()["cursor"] == "");
  t.cmd({{"command", "next"}}); CHECK(t.state()["cursor"] == "");
  t.cmd({{"command", "previous"}}); CHECK(t.state()["cursor"] == "i3");
  t.cmd({{"command", "previous"}}); t.cmd({{"command", "previous"}}); t.cmd({{"command", "previous"}}); CHECK(t.state()["cursor"] == "i1");
}

TEST_CASE("remover o item da antevisão passa a antevisão ao seguinte, e repor devolve-o") {
  Table t; t.three();
  t.cmd({{"command", "remove"}, {"item", "i1"}});
  json s = t.state();
  CHECK(s["items"].size() == 2); CHECK(s["cursor"] == "i2"); CHECK(s["canUndo"] == true);
  t.cmd({{"command", "restore-removed"}});
  s = t.state();
  CHECK(s["items"][0]["id"] == "i1"); CHECK(s["canUndo"] == false);
  CHECK(t.status({{"command", "restore-removed"}}) == 409);
  t.cmd({{"command", "remove"}, {"item", "i3"}}); t.cmd({{"command", "cursor"}, {"item", "i2"}});
  t.cmd({{"command", "remove"}, {"item", "i2"}});
  CHECK(t.state()["cursor"] == "i1");   // era o último: fica o anterior
}

TEST_CASE("remover um item que está no ar não o tira do ar") {
  Table t; t.three();
  t.cmd({{"command", "take"}});
  t.port.calls.clear();
  t.cmd({{"command", "remove"}, {"item", "i1"}});
  CHECK(t.port.count("stop") == 0); CHECK(t.state()["onAir"].size() == 1);
  t.cmd({{"command", "restore-removed"}});
  CHECK(t.statusOf("i1") == "onair");
}

TEST_CASE("mover e duplicar ficam gravados; a cópia fica na antevisão") {
  Table t; t.three();
  t.cmd({{"command", "move"}, {"item", "i3"}, {"to", 0}});
  const json r = t.cmd({{"command", "duplicate"}, {"item", "i1"}});
  const Rundown saved = t.store.load("evento", "alinhamento");
  REQUIRE(saved.items.size() == 4);
  CHECK(saved.items[0].id == "i3"); CHECK(saved.items[1].id == "i1"); CHECK(saved.items[2].id == r["item"].get<std::string>());
  CHECK(t.state()["cursor"] == r["item"]);
}

TEST_CASE("um item de uma cena em falta ou com erros fica no alinhamento com o motivo") {
  Table t;
  t.add("oraculo", "Ana"); t.add("partida");
  t.port.scenes.erase("oraculo");
  const json s = t.state();
  CHECK(s["items"][0]["problem"] == "cena em falta"); CHECK(s["items"][0]["sceneName"] == "oraculo");
  CHECK(s["items"][1]["problem"] == "falta a imagem logo.png");
}

TEST_CASE("pedidos que não se percebem são recusados com 400") {
  Table t; t.three();
  for (const char* body : {"", "{", "[]", "{}", R"({"command":7})", R"({"command":"inventado"})", R"({"command":"edit"})",
                           R"({"command":"edit","item":"i1","layer":"dez"})", R"({"command":"edit","item":"i1","fields":["a"]})",
                           R"({"command":"edit","item":"i1","fields":{"f0":5}})", R"({"command":"move","item":"i1"})",
                           R"({"command":"add"})", R"({"command":"cursor"})", R"({"command":"toggle"})", R"({"command":"take","item":5})"}) {
    CAPTURE(body);
    try { t.desk.command(body, t.now); FAIL("devia ter sido recusado"); } catch (const RundownError& e) { CHECK(e.status() == 400); }
  }
  CHECK(t.state()["items"].size() == 3);
}

TEST_CASE("se o disco recusar a gravação, o pedido falha e o alinhamento fica como estava") {
  TempDir w;
  bool refuse = false;
  ProjectStore store(w.dir, [&](const std::filesystem::path& file, const std::string& text) {
    if (refuse) return false;
    std::ofstream(file, std::ios::binary) << text;
    return true;
  });
  FakePort port; RundownDesk desk(store, port, 20);
  desk.start("", {}, 0);
  desk.command(R"({"command":"add","scene":"oraculo"})", 0);
  refuse = true;
  const auto before = desk.revision();
  try { desk.command(R"({"command":"add","scene":"oraculo"})", 0); FAIL("devia ter falhado"); } catch (const RundownError& e) { CHECK(e.status() == 500); }
  try { desk.command(R"({"command":"remove","item":"i1"})", 0); FAIL("devia ter falhado"); } catch (const RundownError& e) { CHECK(e.status() == 500); }
  const json s = json::parse(desk.json(0));
  CHECK(s["items"].size() == 1); CHECK(s["canUndo"] == false); CHECK(desk.revision() == before);
}

TEST_CASE("a revisão sobe com cada alteração e não com o tempo a passar") {
  Table t; t.three();
  auto r = t.desk.revision();
  t.cmd({{"command", "cursor"}, {"item", "i2"}}); CHECK(t.desk.revision() > r); r = t.desk.revision();
  t.seen({}); t.seen({}); CHECK(t.desk.revision() == r);
  t.cmd({{"command", "take"}}); r = t.desk.revision();
  t.seen({layer(10, "oraculo")}); t.seen({layer(10, "oraculo")}); CHECK(t.desk.revision() == r);
  t.seen({}); CHECK(t.desk.revision() > r);
}

TEST_CASE("a sessão gravada devolve o alinhamento, a posição e os itens que estavam no ar") {
  Table t; t.three();
  const std::string placar = t.add("marcador");
  t.cmd({{"command", "edit"}, {"item", "i1"}, {"duration", 4}});
  t.cmd({{"command", "cursor"}, {"item", "i1"}});
  t.cmd({{"command", "take"}}); t.cmd({{"command", "toggle"}, {"item", placar}});
  const std::string session = t.desk.sessionJson();

  // O motor caiu e voltou: repôs a camada 10 com o oráculo e a 12 com outra cena.
  FakePort port; RundownDesk desk(t.store, port, 20);
  const std::vector<JournalEntry> restored{{10, "oraculo", {{"f0", "Ana"}, {"f1", "Cargo"}}}, {12, "oraculo", {}}, {3, "marcador", {}}};
  desk.start(session, restored, 500);
  json s = json::parse(desk.json(500));
  CHECK(s["cursor"] == "i2"); CHECK(s["lastTaken"] == placar); CHECK(s["items"].size() == 4);
  REQUIRE(s["onAir"].size() == 1);
  CHECK(s["onAir"][0]["item"] == "i1"); CHECK(s["onAir"][0]["remainingMs"] == 4000);   // a contagem recomeça
  CHECK(s["items"][0]["status"] == "onair"); CHECK(s["items"][0]["dirty"] == false);
  CHECK(port.calls.back() == "preview oraculo Bruno");
  CHECK(port.count("play") == 0);                                                      // repor não volta a pôr no ar
}

TEST_CASE("uma sessão que aponta para o que já não existe abre o que houver") {
  Table t; t.three();
  FakePort port; RundownDesk desk(t.store, port, 20);
  desk.start(R"({"version":1,"project":"apagado","rundown":"x","cursor":"i7","lastTaken":"i8","onAir":[{"layer":10,"item":"i1"}]})", {}, 0);
  json s = json::parse(desk.json(0));
  CHECK(s["project"]["id"] == "evento"); CHECK(s["items"].size() == 3); CHECK(s["cursor"] == "i1"); CHECK(s["lastTaken"] == ""); CHECK(s["onAir"].empty());
  RundownDesk other(t.store, port, 20);
  for (const char* broken : {"{", "[]", R"({"project":7})", R"({"project":"../x","rundown":".."})"}) { other.start(broken, {}, 0); CHECK(json::parse(other.json(0))["project"]["id"] == "evento"); }
}

TEST_CASE("projetos: criar, abrir, mudar o nome e apagar") {
  Table t; t.three();
  t.cmd({{"command", "take"}});
  const json created = t.projects({{"command", "create"}, {"name", "Gala"}});
  CHECK(created["project"] == "gala"); CHECK(created["rundown"] == "alinhamento");
  const json domingo = t.projects({{"command", "create-rundown"}, {"project", "gala"}, {"name", "Domingo"}});
  CHECK(domingo["rundown"] == "domingo");

  json list = json::parse(t.desk.projectsJson());
  CHECK(list["open"]["project"] == "evento"); CHECK(list["open"]["rundown"] == "alinhamento");
  REQUIRE(list["projects"].size() == 2); CHECK(list["projects"][1]["name"] == "Gala"); CHECK(list["projects"][1]["rundowns"].size() == 2);
  CHECK(list["projects"][0]["rundowns"][0]["items"] == 3);

  // O que está aberto não se apaga.
  CHECK(t.projectsStatus({{"command", "delete"}, {"project", "evento"}}) == 409);
  CHECK(t.projectsStatus({{"command", "delete-rundown"}, {"project", "evento"}, {"rundown", "alinhamento"}}) == 409);

  // Mudar o nome do que está aberto vê-se logo e fica gravado, sem perder itens.
  t.projects({{"command", "rename-rundown"}, {"project", "evento"}, {"rundown", "alinhamento"}, {"name", "Sábado"}});
  t.projects({{"command", "rename"}, {"project", "evento"}, {"name", "Evento 2026"}});
  CHECK(t.state()["rundown"]["name"] == "Sábado"); CHECK(t.state()["project"]["name"] == "Evento 2026");
  CHECK(t.store.load("evento", "alinhamento").name == "Sábado"); CHECK(t.store.load("evento", "alinhamento").items.size() == 3);

  // Abrir outro alinhamento: os itens deste deixam de estar ligados ao que está no ar, e nada sai do ar.
  t.port.calls.clear();
  t.projects({{"command", "open"}, {"project", "gala"}, {"rundown", "domingo"}});
  const json s = t.state();
  CHECK(s["project"]["id"] == "gala"); CHECK(s["rundown"]["name"] == "Domingo"); CHECK(s["items"].empty()); CHECK(s["onAir"].empty());
  CHECK(s["cursor"] == ""); CHECK(s["lastTaken"] == ""); CHECK(t.port.count("stop") == 0);
  CHECK(t.projectsStatus({{"command", "open"}, {"project", "gala"}, {"rundown", "inventado"}}) == 404);
  CHECK(t.state()["rundown"]["id"] == "domingo");

  const json copy = t.projects({{"command", "duplicate-rundown"}, {"project", "evento"}, {"rundown", "alinhamento"}});
  CHECK(t.store.load("evento", copy["rundown"].get<std::string>()).items.size() == 3);
  t.projects({{"command", "delete-rundown"}, {"project", "evento"}, {"rundown", copy["rundown"]}});
  t.projects({{"command", "delete"}, {"project", "evento"}});
  CHECK(json::parse(t.desk.projectsJson())["projects"].size() == 1);
  for (const char* body : {"", "{}", R"({"command":"inventado"})", R"({"command":"create"})", R"({"command":"open","project":"gala"})"}) {
    try { t.desk.projectsCommand(body, t.now); FAIL("devia ter sido recusado"); } catch (const RundownError& e) { CHECK(e.status() == 400); }
  }
}

TEST_CASE("a tecla F põe no ar o item que a tem e volta a tirá-lo, como no teclado do Studio") {
  Table t;
  t.three();
  t.cmd({{"command", "edit"}, {"item", "i2"}, {"key", "F3"}});
  t.port.calls.clear();
  t.cmd({{"command", "key"}, {"key", "F3"}});
  CHECK(t.port.count("play oraculo 10") == 1);
  CHECK(t.statusOf("i2") == "onair");
  t.cmd({{"command", "key"}, {"key", "F3"}});
  CHECK(t.port.count("stop 10") == 1);
  CHECK(t.statusOf("i2") == "leaving");
}

TEST_CASE("uma tecla sem item é 404 e uma tecla que não existe é 400") {
  Table t;
  t.three();
  CHECK(t.status({{"command", "key"}, {"key", "F5"}}) == 404);
  CHECK(t.status({{"command", "key"}, {"key", "F13"}}) == 400);
  CHECK(t.status({{"command", "key"}, {"key", ""}}) == 400);
  CHECK(t.status({{"command", "key"}}) == 400);
}

TEST_CASE("limpar tira tudo do ar de uma vez e os itens deixam de estar no ar") {
  Table t;
  t.three();
  t.cmd({{"command", "take"}});
  CHECK(t.statusOf("i1") == "onair");
  t.port.calls.clear();
  t.cmd({{"command", "clear"}});
  CHECK(t.port.count("clearAll") == 1);
  CHECK(t.state()["onAir"].empty());
  CHECK(t.statusOf("i1").empty());
}

TEST_CASE("se o motor recusa limpar, o erro chega e o que estava no ar continua a constar") {
  Table t;
  t.three();
  t.cmd({{"command", "take"}});
  t.port.clearResult = {503, "o render não responde"};
  CHECK(t.status({{"command", "clear"}}) == 503);
  CHECK(t.statusOf("i1") == "onair");
}

// --- Fontes de dados -------------------------------------------------------------------------------------

namespace {
// Um oráculo cujo primeiro campo vem do placar, no ar na camada 10.
void onAirFromData(Table& t) {
  t.data.setTable("placar", parseCsv("casa\nBenfica\n"));
  t.add("oraculo", "{{placar.casa}}");
  t.cmd({{"command", "cursor"}, {"item", "i1"}});
  t.cmd({{"command", "take"}});
}
}  // namespace

TEST_CASE("fontes: ao pôr no ar o modelo troca-se pelo valor, e o item guarda o modelo") {
  Table t;
  onAirFromData(t);
  CHECK(t.port.lastFields.at("f0") == "Benfica");
  CHECK(t.state()["items"][0]["fields"]["f0"] == "{{placar.casa}}");
  CHECK(t.statusOf("i1") == "onair");
}

TEST_CASE("fontes: quando a fonte muda, o que está no ar atualiza-se sem repetir a animação") {
  Table t;
  onAirFromData(t);
  t.port.calls.clear();
  t.data.setTable("placar", parseCsv("casa\nSporting\n"));
  t.desk.dataChanged(t.now);
  CHECK(t.port.count("update 10") == 1);
  CHECK(t.port.count("play") == 0);
  CHECK(t.port.lastFields.at("f0") == "Sporting");
  t.desk.dataChanged(t.now);                       // nada mudou desde então
  CHECK(t.port.count("update") == 1);
}

TEST_CASE("fontes: um item sem modelos não leva updates quando os dados mudam") {
  Table t;
  t.data.setTable("placar", parseCsv("casa\nBenfica\n"));
  t.add("oraculo", "Ana");
  t.cmd({{"command", "cursor"}, {"item", "i1"}});
  t.cmd({{"command", "take"}});
  t.port.calls.clear();
  t.data.setTable("placar", parseCsv("casa\nSporting\n"));
  t.desk.dataChanged(t.now);
  CHECK(t.port.count("update") == 0);
}

TEST_CASE("fontes: editar o texto de um item no ar não vai para o ar com os dados, só com Atualizar") {
  Table t;
  onAirFromData(t);
  t.cmd({{"command", "edit"}, {"item", "i1"}, {"fields", {{"f0", "{{placar.casa}} (editado)"}}}});
  CHECK(t.state()["items"][0]["dirty"] == true);
  t.port.calls.clear();
  t.data.setTable("placar", parseCsv("casa\nSporting\n"));
  t.desk.dataChanged(t.now);
  CHECK(t.port.lastFields.at("f0") == "Sporting");     // o modelo que está no ar, não o editado
  CHECK(t.state()["items"][0]["dirty"] == true);
  t.cmd({{"command", "update"}, {"item", "i1"}});
  CHECK(t.port.lastFields.at("f0") == "Sporting (editado)");
  CHECK(t.state()["items"][0]["dirty"] == false);
}

TEST_CASE("fontes: um item com modelos e dados iguais aos do ar não aparece como alterado") {
  Table t;
  onAirFromData(t);
  CHECK(t.state()["items"][0]["dirty"] == false);
  t.data.setTable("placar", parseCsv("casa\nSporting\n"));
  t.desk.dataChanged(t.now);
  CHECK(t.state()["items"][0]["dirty"] == false);
}

TEST_CASE("fontes: um update recusado repete-se na vez seguinte") {
  Table t;
  onAirFromData(t);
  t.port.calls.clear();
  t.port.updateResult = {503, "ocupado"};
  t.data.setTable("placar", parseCsv("casa\nSporting\n"));
  t.desk.dataChanged(t.now);
  CHECK(t.port.count("update") == 1);
  t.port.updateResult = {};
  t.desk.dataChanged(t.now);
  CHECK(t.port.count("update") == 2);
  CHECK(t.port.lastFields.at("f0") == "Sporting");
}

TEST_CASE("fontes: um item que está a sair não recebe updates") {
  Table t;
  onAirFromData(t);
  t.cmd({{"command", "out"}});
  t.port.calls.clear();
  t.data.setTable("placar", parseCsv("casa\nSporting\n"));
  t.desk.dataChanged(t.now);
  CHECK(t.port.count("update") == 0);
}

TEST_CASE("fontes: a antevisão mostra o valor e refaz-se quando a fonte muda") {
  Table t;
  t.data.setTable("placar", parseCsv("casa\nBenfica\n"));
  t.add("oraculo", "{{placar.casa}}");
  t.cmd({{"command", "cursor"}, {"item", "i1"}});
  CHECK(t.port.count("preview oraculo Benfica") >= 1);
  t.port.calls.clear();
  t.data.setTable("placar", parseCsv("casa\nSporting\n"));
  t.desk.dataChanged(t.now);
  CHECK(t.port.count("preview oraculo Sporting") == 1);
}

TEST_CASE("fontes: uma referência que não existe dá texto vazio em vez de deixar o modelo à vista") {
  Table t;
  t.add("oraculo", "[{{nada.x}}]");
  t.cmd({{"command", "cursor"}, {"item", "i1"}});
  t.cmd({{"command", "take"}});
  CHECK(t.port.lastFields.at("f0") == "[]");
}

TEST_CASE("fontes: sem fontes configuradas o texto vai tal como está") {
  TempDir w; ProjectStore store{w.dir}; FakePort port;
  RundownDesk desk{store, port, 20};     // sem setData
  desk.start("", {}, 100);
  const std::string id = json::parse(desk.command(R"({"command":"add","scene":"oraculo"})", 100))["item"];
  desk.command(json({{"command", "edit"}, {"item", id}, {"fields", {{"f0", "{{a.b}}"}}}}).dump(), 100);
  desk.command(json({{"command", "take"}, {"item", id}}).dump(), 100);
  CHECK(port.lastFields.at("f0") == "{{a.b}}");
}
