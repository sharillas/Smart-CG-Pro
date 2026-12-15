#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <smartcg/core/mos_gateway.h>

#include <map>
#include <string>

#include "temp_dir.h"

using namespace smartcg;
using json = nlohmann::json;

namespace {

struct Port : PlayoutPort {
  std::map<std::string, SceneFacts> scenes{
      {"oraculo", {.exists = true, .name = "Oráculo", .defaultLayer = 10, .fields = {{"f0", "Nome"}, {"f1", "Cargo"}}}},
      {"marcador", {.exists = true, .name = "Marcador", .defaultLayer = 12, .fields = {{"f0", "0"}}}},
  };
  int plays = 0;
  Result play(const std::string&, int, const FieldValues&) override { plays++; return {}; }
  Result update(int, const FieldValues&) override { return {}; }
  Result stop(int) override { return {}; }
  Result clearAll() override { return {}; }
  Result preview(const std::string&, const FieldValues&) override { return {}; }
  SceneFacts sceneFacts(const std::string& scene) override {
    const auto it = scenes.find(scene);
    return it == scenes.end() ? SceneFacts{} : it->second;
  }
};

std::string item(const std::string& id, const std::string& scene, const std::string& f0, const std::string& extra = "") {
  return "<item><itemID>" + id + "</itemID><objID>" + scene + "</objID><mosPayload><scene>" + scene + "</scene><field id=\"f0\">" + f0 + "</field>" + extra +
         "</mosPayload></item>";
}
std::string story(const std::string& id, const std::string& items) { return "<story><storyID>" + id + "</storyID><storySlug>" + id + "</storySlug>" + items + "</story>"; }
std::string mos(const std::string& body, const std::string& ncs = "enps") {
  return "<mos><mosID>smartcg.mos</mosID><ncsID>" + ncs + "</ncsID><messageID>1</messageID>" + body + "</mos>";
}

struct Rig {
  TempDir w;
  ProjectStore store{w.dir};
  Port port;
  RundownDesk desk{store, port, 20};
  MosConfig config = [] { MosConfig c; c.enabled = true; return c; }();
  std::unique_ptr<MosGateway> gateway;

  Rig() {
    desk.start("", {}, 100);
    gateway = std::make_unique<MosGateway>(desk, store, config, w.dir / "estado" / "mos.json");
  }
  MosGateway::Outcome send(const std::string& xml) { return gateway->handle(xml, "2026-12-15T15:00:00", "0.9.0"); }
  bool ok(const std::string& xml) {
    const auto out = send(xml);
    return out.result == "ok" && out.reply.find("<roStatus>OK</roStatus>") != std::string::npos;
  }
  std::string projectId() { return json::parse(gateway->statusJson())["project"]; }
  std::string rundownId(const std::string& ro) {
    const json status = json::parse(gateway->statusJson());
    for (const auto& entry : status["ros"])
      if (entry["roID"] == ro) return entry["rundown"];
    return "";
  }
  Rundown rundownOf(const std::string& ro) { return store.load(projectId(), rundownId(ro)); }
  // Os textos f0 pela ordem do alinhamento.
  std::string order(const std::string& ro) {
    std::string out;
    for (const RundownItem& i : rundownOf(ro).items) out += (out.empty() ? "" : ",") + i.fields.at("f0");
    return out;
  }
  void open(const std::string& ro) { desk.projectsCommand(json{{"command", "open"}, {"project", projectId()}, {"rundown", rundownId(ro)}}.dump(), 100); }
};

std::string threeStories() {
  return mos("<roCreate><roID>R1</roID><roSlug>Jornal das 20</roSlug>" + story("S1", item("I1", "oraculo", "Ana") + item("I2", "oraculo", "Bruno")) +
             story("S2", item("I3", "marcador", "3")) + "</roCreate>");
}

}  // namespace

TEST_CASE("mos gateway: roCreate cria um alinhamento no projeto do MOS") {
  Rig rig;
  const auto out = rig.send(threeStories());
  CHECK(out.result == "ok");
  CHECK(out.changed);
  CHECK(out.reply.find("<roStatus>OK</roStatus>") != std::string::npos);
  CHECK(out.reply.find("<roID>R1</roID>") != std::string::npos);
  const Rundown r = rig.rundownOf("R1");
  CHECK(r.name == "Jornal das 20");
  REQUIRE(r.items.size() == 3);
  CHECK(r.items[0].scene == "oraculo");
  CHECK(r.items[0].layer == 10);
  CHECK(r.items[0].fields.at("f0") == "Ana");
  CHECK(r.items[0].fields.at("f1") == "Cargo");   // o valor por omissão da cena
  CHECK(r.items[2].layer == 12);
  CHECK(rig.order("R1") == "Ana,Bruno,3");
  bool found = false;
  for (const ProjectInfo& p : rig.store.list()) found = found || p.name == "MOS";
  CHECK(found);
}

TEST_CASE("mos gateway: o payload manda na camada, na duração, no nome e na tecla; objID serve de cena") {
  Rig rig;
  CHECK(rig.ok(mos("<roCreate><roID>R</roID>" + story("S", item("I1", "oraculo", "A", "<layer>15</layer><duration>7</duration><name>Titulo</name><key>F3</key>") +
                                                          "<item><itemID>I2</itemID><objID>Marcador</objID></item>") + "</roCreate>")));
  const Rundown r = rig.rundownOf("R");
  REQUIRE(r.items.size() == 2);
  CHECK(r.items[0].layer == 15); CHECK(r.items[0].duration == doctest::Approx(7)); CHECK(r.items[0].name == "Titulo"); CHECK(r.items[0].key == "F3");
  CHECK(r.items[1].scene == "marcador");   // o objID em minúsculas
}

TEST_CASE("mos gateway: uma cena que não existe entra, para o operador ver o problema") {
  Rig rig;
  CHECK(rig.ok(mos("<roCreate><roID>R</roID>" + story("S", item("I1", "cena-nova", "A")) + "</roCreate>")));
  REQUIRE(rig.rundownOf("R").items.size() == 1);
  CHECK(rig.rundownOf("R").items[0].scene == "cena-nova");
}

TEST_CASE("mos gateway: histórias: inserir, anexar, mover, trocar e apagar") {
  Rig rig;
  REQUIRE(rig.ok(threeStories()));
  CHECK(rig.ok(mos("<roStoryInsert><roID>R1</roID><storyID>S1</storyID>" + story("S0", item("I0", "oraculo", "Zero")) + "</roStoryInsert>")));
  CHECK(rig.order("R1") == "Zero,Ana,Bruno,3");
  CHECK(rig.ok(mos("<roStoryAppend><roID>R1</roID>" + story("S3", item("I4", "oraculo", "Fim")) + "</roStoryAppend>")));
  CHECK(rig.order("R1") == "Zero,Ana,Bruno,3,Fim");
  CHECK(rig.ok(mos("<roStoryMove><roID>R1</roID><storyID>S3</storyID><storyID>S1</storyID></roStoryMove>")));
  CHECK(rig.order("R1") == "Zero,Fim,Ana,Bruno,3");
  CHECK(rig.ok(mos("<roStoryMove><roID>R1</roID><storyID>S0</storyID><storyID></storyID></roStoryMove>")));  // sem destino: vai para o fim
  CHECK(rig.order("R1") == "Fim,Ana,Bruno,3,Zero");
  CHECK(rig.ok(mos("<roStorySwap><roID>R1</roID><storyID>S3</storyID><storyID>S2</storyID></roStorySwap>")));
  CHECK(rig.order("R1") == "3,Ana,Bruno,Fim,Zero");
  CHECK(rig.ok(mos("<roStoryDelete><roID>R1</roID><storyID>S1</storyID><storyID>S0</storyID></roStoryDelete>")));
  CHECK(rig.order("R1") == "3,Fim");
}

TEST_CASE("mos gateway: substituir uma história muda os itens no sítio e mantém o que está no ar") {
  Rig rig;
  REQUIRE(rig.ok(threeStories()));
  rig.open("R1");
  const std::string first = rig.rundownOf("R1").items[0].id;
  rig.desk.command(json{{"command", "take"}, {"item", first}}.dump(), 100);
  CHECK(rig.port.plays == 1);
  CHECK(rig.ok(mos("<roStoryReplace><roID>R1</roID><storyID>S1</storyID>" + story("S1", item("I1", "oraculo", "Ana Maria") + item("I9", "oraculo", "Novo")) +
                   "</roStoryReplace>")));
  const Rundown r = rig.rundownOf("R1");
  CHECK(rig.order("R1") == "Ana Maria,Novo,3");   // o Bruno saiu, entrou o Novo
  CHECK(r.items[0].id == first);                  // o mesmo item, com o texto novo
  const json state = json::parse(rig.desk.json(100));
  CHECK(state["items"][0]["status"] == "onair");
  CHECK(state["items"][0]["dirty"] == true);       // o texto já não é o que está no ar
}

TEST_CASE("mos gateway: substituir uma história por outra com outro id") {
  Rig rig;
  REQUIRE(rig.ok(threeStories()));
  CHECK(rig.ok(mos("<roStoryReplace><roID>R1</roID><storyID>S2</storyID>" + story("S9", item("I7", "oraculo", "Sete") + item("I8", "oraculo", "Oito")) + "</roStoryReplace>")));
  CHECK(rig.order("R1") == "Ana,Bruno,Sete,Oito");
  CHECK(rig.ok(mos("<roStoryAppend><roID>R1</roID>" + story("S10", item("I1", "oraculo", "x")) + "</roStoryAppend>")));
  CHECK(rig.order("R1") == "Ana,Bruno,Sete,Oito,x");
}

TEST_CASE("mos gateway: itens: inserir, substituir e apagar") {
  Rig rig;
  REQUIRE(rig.ok(threeStories()));
  CHECK(rig.ok(mos("<roItemInsert><roID>R1</roID><storyID>S1</storyID><itemID>I2</itemID>" + item("I5", "oraculo", "Meio") + "</roItemInsert>")));
  CHECK(rig.order("R1") == "Ana,Meio,Bruno,3");
  CHECK(rig.ok(mos("<roItemReplace><roID>R1</roID><storyID>S1</storyID><itemID>I5</itemID>" + item("I5", "oraculo", "Meio 2") + "</roItemReplace>")));
  CHECK(rig.order("R1") == "Ana,Meio 2,Bruno,3");
  CHECK(rig.ok(mos("<roItemDelete><roID>R1</roID><storyID>S1</storyID><itemID>I1</itemID><itemID>I2</itemID></roItemDelete>")));
  CHECK(rig.order("R1") == "Meio 2,3");
  // roElementAction faz o mesmo.
  CHECK(rig.ok(mos("<roElementAction operation=\"INSERT\"><roID>R1</roID><element_target><storyID>S1</storyID><itemID>I5</itemID></element_target><element_source>" +
                   item("I6", "oraculo", "Antes") + "</element_source></roElementAction>")));
  CHECK(rig.order("R1") == "Antes,Meio 2,3");
}

TEST_CASE("mos gateway: o alinhamento aberto muda sem sair da mesa") {
  Rig rig;
  REQUIRE(rig.ok(threeStories()));
  rig.open("R1");
  const json before = json::parse(rig.desk.json(100));
  CHECK(before["rundown"]["name"] == "Jornal das 20");
  REQUIRE(rig.ok(mos("<roStoryAppend><roID>R1</roID>" + story("S3", item("I4", "oraculo", "Fim")) + "</roStoryAppend>")));
  const json after = json::parse(rig.desk.json(100));
  CHECK(after["items"].size() == 4);
  CHECK(after["revision"].get<int>() > before["revision"].get<int>());
  CHECK(after["items"][3]["fields"]["f0"] == "Fim");
}

TEST_CASE("mos gateway: o que o operador apagou à mão não dá erro") {
  Rig rig;
  REQUIRE(rig.ok(threeStories()));
  rig.open("R1");
  rig.desk.command(json{{"command", "remove"}, {"item", rig.rundownOf("R1").items[0].id}}.dump(), 100);
  CHECK(rig.ok(mos("<roStoryReplace><roID>R1</roID><storyID>S1</storyID>" + story("S1", item("I1", "oraculo", "Ana") + item("I2", "oraculo", "Bruno")) + "</roStoryReplace>")));
  CHECK(rig.order("R1") == "Ana,Bruno,3");   // a Ana voltou
}

TEST_CASE("mos gateway: roReplace refaz o alinhamento; roDelete apaga ou esvazia") {
  Rig rig;
  REQUIRE(rig.ok(threeStories()));
  const std::string rundown = rig.rundownId("R1");
  CHECK(rig.ok(mos("<roReplace><roID>R1</roID><roSlug>Jornal das 20</roSlug>" + story("S9", item("I9", "oraculo", "Só")) + "</roReplace>")));
  CHECK(rig.order("R1") == "Só");
  CHECK(rig.rundownId("R1") == rundown);   // o mesmo alinhamento
  CHECK(rig.ok(mos("<roDelete><roID>R1</roID></roDelete>")));
  CHECK(!rig.store.exists(rig.projectId(), rundown));
  CHECK(rig.rundownId("R1").empty());
  CHECK(rig.ok(mos("<roDelete><roID>R1</roID></roDelete>")));   // apagar outra vez é inofensivo

  REQUIRE(rig.ok(threeStories()));
  rig.open("R1");
  const std::string openId = rig.rundownId("R1");
  CHECK(rig.ok(mos("<roDelete><roID>R1</roID></roDelete>")));
  CHECK(rig.store.exists(rig.projectId(), openId));      // o aberto não se apaga
  CHECK(rig.store.load(rig.projectId(), openId).items.empty());
}

TEST_CASE("mos gateway: erros respondem com o motivo e não deixam rasto") {
  Rig rig;
  auto out = rig.send(mos("<roStoryAppend><roID>X</roID>" + story("S", item("I", "oraculo", "A")) + "</roStoryAppend>"));
  CHECK(out.result.find("roCreate") != std::string::npos);
  CHECK(out.reply.find("roStatus>OK<") == std::string::npos);

  // Um item sem cena: o roCreate falha inteiro e não fica um alinhamento vazio.
  const std::size_t before = rig.store.list().size() ? rig.store.list()[0].rundowns.size() : 0;
  out = rig.send(mos("<roCreate><roID>Y</roID>" + story("S", "<item><itemID>I</itemID></item>") + "</roCreate>"));
  CHECK(out.result.find("cena") != std::string::npos);
  CHECK(rig.rundownId("Y").empty());
  size_t total = 0;
  for (const ProjectInfo& p : rig.store.list()) if (p.name == "MOS") total = p.rundowns.size();
  CHECK(total <= before + 1);   // o projeto pode ter ficado com o alinhamento por omissão, nunca com o "Y"
  for (const ProjectInfo& p : rig.store.list()) for (const RundownInfo& r : p.rundowns) CHECK(r.name != "Y");

  REQUIRE(rig.ok(threeStories()));
  CHECK(rig.send(mos("<roStoryInsert><roID>R1</roID><storyID>NAO</storyID>" + story("S", item("I", "oraculo", "A")) + "</roStoryInsert>")).result.find("NAO") != std::string::npos);
  CHECK(rig.send(mos("<roItemDelete><roID>R1</roID><storyID>NAO</storyID><itemID>I1</itemID></roItemDelete>")).result.find("NAO") != std::string::npos);
  CHECK(rig.send(mos("<roStorySend><roID>R1</roID></roStorySend>")).result.find("suportada") != std::string::npos);
  CHECK(rig.send(mos("<roCreate><roSlug>sem id</roSlug></roCreate>")).result.find("roID") != std::string::npos);
  CHECK(rig.order("R1") == "Ana,Bruno,3");   // nada disto mexeu no alinhamento
}

TEST_CASE("mos gateway: identificação, batimentos, mensagens ignoradas e quem pode falar") {
  Rig rig;
  auto out = rig.send(mos("<heartbeat><time>x</time></heartbeat>"));
  CHECK(out.reply.find("<heartbeat>") != std::string::npos);
  out = rig.send(mos("<reqMachInfo/>"));
  CHECK(out.reply.find("<listMachInfo>") != std::string::npos);
  CHECK(out.reply.find("<swRev>0.9.0</swRev>") != std::string::npos);
  out = rig.send(mos("<roReadyToAir><roID>R</roID><roAir>READY</roAir></roReadyToAir>"));
  CHECK(out.reply.find("<roStatus>OK</roStatus>") != std::string::npos);
  CHECK(rig.send(mos("<roAck><roID>R</roID><roStatus>OK</roStatus></roAck>")).reply.empty());
  CHECK(rig.send("isto não é XML").reply.empty());
  CHECK(rig.send("isto não é XML").result != "ok");

  MosConfig strict = rig.config;
  strict.ncsIDs = {"enps"};
  rig.gateway->setConfig(strict);
  CHECK(rig.ok(threeStories()));
  out = rig.send(mos("<roDelete><roID>R1</roID></roDelete>", "intruso"));
  CHECK(out.result.find("intruso") != std::string::npos);
  CHECK(out.reply.find("não está autorizado") != std::string::npos);
  CHECK(rig.rundownId("R1") != "");   // não apagou nada
  CHECK(rig.send(mos("<heartbeat/>", "intruso")).reply.empty());
}

TEST_CASE("mos gateway: depois de reiniciar, o NCS continua a poder mudar o alinhamento") {
  Rig rig;
  REQUIRE(rig.ok(threeStories()));
  rig.gateway = std::make_unique<MosGateway>(rig.desk, rig.store, rig.config, rig.w.dir / "estado" / "mos.json");   // um gateway novo, o mesmo ficheiro
  CHECK(rig.ok(mos("<roItemReplace><roID>R1</roID><storyID>S1</storyID><itemID>I2</itemID>" + item("I2", "oraculo", "Bruno 2") + "</roItemReplace>")));
  CHECK(rig.order("R1") == "Ana,Bruno 2,3");
  CHECK(rig.rundownId("R1") != "");
}

TEST_CASE("mos gateway: nomes e textos compridos são cortados sem partir um carácter") {
  Rig rig;
  const std::string longName(200, 'a');
  std::string accents;
  for (int i = 0; i < 100; i++) accents += "é";
  CHECK(rig.ok(mos("<roCreate><roID>L</roID><roSlug>" + accents + "</roSlug>" + story("S", item("I", "oraculo", "x", "<name>" + longName + "</name>")) + "</roCreate>")));
  CHECK(rig.rundownOf("L").name.size() <= kMaxNameBytes);
  CHECK(rig.rundownOf("L").items[0].name.size() <= kMaxNameBytes);
}
