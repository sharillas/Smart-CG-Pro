#include <doctest/doctest.h>
#include <smartcg/core/rundown.h>

#include "engine_helpers.h"

using namespace smartcg;

namespace {

// O alinhamento aberto, como a API o devolve.
QJsonObject rundown(EngineUnderTest& engine) { return engine.getJson("/api/rundown"); }

QString statusOf(EngineUnderTest& engine, const QString& item) {
  for (const auto& entry : rundown(engine)["items"].toArray())
    if (entry.toObject()["id"].toString() == item) return entry.toObject()["status"].toString();
  return QStringLiteral("?");
}

// Dois oráculos (Ana e Bruno) na camada 10, com a antevisão no primeiro.
void twoItems(EngineUnderTest& engine) {
  REQUIRE(engine.post("/api/rundown", R"({"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"Ana"}})").status == 200);
  REQUIRE(engine.post("/api/rundown", R"({"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"Bruno"}})").status == 200);
  REQUIRE(engine.post("/api/rundown", R"({"command":"cursor","item":"i1"})").status == 200);
}

}  // namespace

TEST_CASE("API do alinhamento: um motor novo abre o projeto Evento, vazio, e diz onde estão os monitores") {
  EngineUnderTest engine;
  const QJsonObject r = rundown(engine);
  CHECK(r["project"].toObject()["name"].toString() == "Evento"); CHECK(r["rundown"].toObject()["id"].toString() == "alinhamento");
  CHECK(r["items"].toArray().isEmpty()); CHECK(r["cursor"].toString().isEmpty());
  const QJsonObject projects = engine.getJson("/api/projects");
  CHECK(projects["projects"].toArray().size() == 1); CHECK(projects["open"].toObject()["project"].toString() == "evento");
  const QJsonObject monitors = engine.getJson("/api/state")["monitors"].toObject();
  CHECK(monitors["name"].toString().startsWith("Local\\SmartCGPro.monitores.")); CHECK(monitors["width"].toInt() == 960); CHECK(monitors["height"].toInt() == 540);
  CHECK(engine.get("/api/preview.png?width=320").body.startsWith("\x89PNG"));
}

TEST_CASE("API do alinhamento: preparar, pôr no ar pela ordem e tirar; o WebSocket e o disco acompanham") {
  EngineUnderTest engine; auto ws = engine.openWebSocket();
  CHECK(ws.waitForEvent([](const QJsonObject& e) { return e["event"].toString() == "rundown" && e["items"].toArray().isEmpty(); }, 2.0));
  twoItems(engine);
  const Rundown saved = parseRundown(engine.read("projetos/evento/alinhamentos/alinhamento.json"));
  REQUIRE(saved.items.size() == 2); CHECK(saved.items[1].fields.at("f0") == "Bruno"); CHECK(saved.items[0].fields.at("f1") == "Diretora de Produção");

  const QByteArray previewAna = engine.get("/api/preview.png?width=320").body;
  CHECK(engine.post("/api/rundown", R"({"command":"take"})").status == 200);
  engine.waitForState(10, "hold");
  const QJsonObject state = engine.getJson("/api/state");
  CHECK(state["layers"][0]["fields"]["f0"].toString() == "Ana");
  QJsonObject r = rundown(engine);
  CHECK(r["cursor"].toString() == "i2"); CHECK(r["lastTaken"].toString() == "i1"); CHECK(statusOf(engine, "i1") == "onair");
  CHECK(r["onAir"].toArray().size() == 1); CHECK(r["onAir"][0]["layer"].toInt() == 10);
  CHECK(ws.waitForEvent([](const QJsonObject& e) { return e["event"].toString() == "rundown" && e["onAir"].toArray().size() == 1 && e["cursor"].toString() == "i2"; }, 2.0));
  REQUIRE(waitUntil([&] { return engine.get("/api/preview.png?width=320").body != previewAna; }, 2.0));   // a antevisão passou ao Bruno

  CHECK(engine.post("/api/rundown", R"({"command":"out"})").status == 200);
  engine.waitForEmpty();
  REQUIRE(waitUntil([&] { return rundown(engine)["onAir"].toArray().isEmpty(); }, 3.0));   // o motor dá por o item ter saído
  CHECK(statusOf(engine, "i1") == "");
  CHECK(ws.waitForEvent([](const QJsonObject& e) { return e["event"].toString() == "rundown" && e["lastTaken"].toString() == "i1" && e["onAir"].toArray().isEmpty(); }, 2.0));
  CHECK(engine.post("/api/rundown", R"({"command":"out"})").status == 409);

  CHECK(engine.post("/api/rundown", "lixo").status == 400);
  CHECK(engine.post("/api/rundown", R"({"command":"inventado"})").status == 400);
  CHECK(engine.post("/api/rundown", R"({"command":"take","item":"i99"})").status == 404);
  CHECK(engine.post("/api/rundown", R"({"command":"add","scene":"nao-existe"})").status == 404);
}

TEST_CASE("API do alinhamento: a tecla de um item alterna, e um item com tempo no ar sai sozinho") {
  EngineUnderTest engine;
  twoItems(engine);
  CHECK(engine.post("/api/rundown", R"({"command":"edit","item":"i2","layer":12,"key":"F5","duration":0.8})").status == 200);
  CHECK(engine.post("/api/rundown", R"({"command":"toggle","item":"i2"})").status == 200);
  engine.waitForState(12, "hold");
  CHECK(rundown(engine)["cursor"].toString() == "i1");
  CHECK(rundown(engine)["onAir"][0]["remainingMs"].toInt() > 0);
  engine.waitForEmpty();                                           // ninguém pediu para sair
  REQUIRE(waitUntil([&] { return statusOf(engine, "i2") == ""; }, 3.0));
}

TEST_CASE("API do alinhamento: um grafismo posto por fora na mesma camada desliga o item, e limpar desliga todos") {
  EngineUnderTest engine;
  twoItems(engine);
  CHECK(engine.post("/api/rundown", R"({"command":"take"})").status == 200);
  engine.waitForState(10, "hold");
  CHECK(engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo","layer":10,"fields":{"f0":"De fora"}})").status == 200);
  CHECK(statusOf(engine, "i1") == "");
  CHECK(engine.post("/api/rundown", R"({"command":"take","item":"i1"})").status == 200);
  CHECK(statusOf(engine, "i1") == "onair");
  CHECK(engine.post("/api/clear", "").status == 200);
  CHECK(rundown(engine)["onAir"].toArray().isEmpty());
}

TEST_CASE("API do alinhamento: corrigir o texto de um item que está no ar") {
  EngineUnderTest engine;
  twoItems(engine);
  CHECK(engine.post("/api/rundown", R"({"command":"take"})").status == 200);
  engine.waitForState(10, "hold");
  CHECK(engine.post("/api/rundown", R"({"command":"edit","item":"i1","fields":{"f0":"Ana Sousa"}})").status == 200);
  CHECK(rundown(engine)["items"][0]["dirty"].toBool());
  CHECK(engine.getJson("/api/state")["layers"][0]["fields"]["f0"].toString() == "Ana");      // nada muda no ar sozinho
  CHECK(engine.post("/api/rundown", R"({"command":"update","item":"i1"})").status == 200);
  REQUIRE(waitUntil([&] { return engine.getJson("/api/state")["layers"][0]["fields"]["f0"].toString() == "Ana Sousa"; }, 2.0));
  CHECK(engine.stateOf(10) == "hold");                                                          // sem repetir a animação
  CHECK_FALSE(rundown(engine)["items"][0]["dirty"].toBool());
}

TEST_CASE("depois de morto à força, o motor volta ao mesmo alinhamento, na mesma posição, com o item ligado à sua camada") {
  EngineUnderTest engine;
  twoItems(engine);
  CHECK(engine.post("/api/rundown", R"({"command":"take"})").status == 200);
  engine.waitForState(10, "hold");
  REQUIRE(waitUntil([&] { return engine.read("estado/sessao.json").find("\"i2\"") != std::string::npos; }, 2.0));
  engine.killAndRestart();
  const QJsonObject r = rundown(engine);
  CHECK(r["items"].toArray().size() == 2); CHECK(r["cursor"].toString() == "i2"); CHECK(r["lastTaken"].toString() == "i1");
  REQUIRE(r["onAir"].toArray().size() == 1);
  CHECK(r["onAir"][0]["item"].toString() == "i1"); CHECK(r["onAir"][0]["layer"].toInt() == 10); CHECK(statusOf(engine, "i1") == "onair");
  CHECK(engine.stateOf(10) == "hold");
  CHECK(engine.post("/api/rundown", R"({"command":"out"})").status == 200);                    // e continua a poder tirá-lo
  engine.waitForEmpty();
}

TEST_CASE("fecho a pedido: o alinhamento e a posição ficam para a próxima vez, com nada no ar") {
  EngineUnderTest engine;
  twoItems(engine);
  CHECK(engine.post("/api/rundown", R"({"command":"take"})").status == 200);
  engine.waitForState(10, "hold");
  CHECK(engine.shutdownAndWait() == 0);
  engine.startAgain();
  const QJsonObject r = rundown(engine);
  CHECK(r["items"].toArray().size() == 2); CHECK(r["cursor"].toString() == "i2"); CHECK(r["onAir"].toArray().isEmpty());
  CHECK(statusOf(engine, "i1") == ""); CHECK(engine.getJson("/api/state")["layers"].toArray().isEmpty());
}

TEST_CASE("API dos projetos: criar, abrir e proteger o que está aberto") {
  EngineUnderTest engine;
  twoItems(engine);
  const QJsonObject created = QJsonDocument::fromJson(engine.post("/api/projects", R"({"command":"create","name":"Gala de Sábado"})").body).object();
  CHECK(created["project"].toString() == "gala-de-sabado");
  CHECK(engine.post("/api/projects", R"({"command":"delete","project":"evento"})").status == 409);
  CHECK(engine.post("/api/projects", R"({"command":"open","project":"gala-de-sabado","rundown":"alinhamento"})").status == 200);
  CHECK(rundown(engine)["project"].toObject()["name"].toString() == "Gala de Sábado"); CHECK(rundown(engine)["items"].toArray().isEmpty());
  CHECK(engine.post("/api/projects", R"({"command":"delete","project":"evento"})").status == 200);
  CHECK(engine.getJson("/api/projects")["projects"].toArray().size() == 1);
  CHECK(std::filesystem::exists(engine.workspacePath() / "lixo"));                             // apagar não destrói
  CHECK(engine.post("/api/projects", R"({"command":"open","project":"../..","rundown":"x"})").status == 400);
  CHECK(engine.post("/api/projects", "{").status == 400);
  engine.killAndRestart();                                                                      // o motor volta ao que estava aberto
  CHECK(rundown(engine)["project"].toObject()["id"].toString() == "gala-de-sabado");
}
