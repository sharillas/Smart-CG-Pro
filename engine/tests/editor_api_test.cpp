#include <doctest/doctest.h>
#include <smartcg/core/scene_json.h>

#include "engine_helpers.h"

using namespace smartcg;

namespace {

QJsonObject reply(const HttpResult& result) { return QJsonDocument::fromJson(result.body).object(); }

// Uma cena com uma barra e um nome ligado a um campo, como o editor a enviaria.
QString sceneJson(const QString& id, int nameX = 170) {
  return QStringLiteral(R"j({"format":"smartcg.scene","version":1,"id":"%1","name":"Barra","width":1920,"height":1080,
    "fields":[{"id":"f0","title":"Nome","default":"Maria"}],
    "nodes":[{"id":"barra","kind":"rect","x":120,"y":820,"width":1100,"height":170,"fill":"#12355B","editor":{"in":{"preset":"fade"}}},
             {"id":"nome","kind":"text","x":%2,"y":845,"field":"f0","text":"Maria","fontSize":64,"maxWidth":900}]})j").arg(id).arg(nameX);
}

}  // namespace

TEST_CASE("API das cenas: criar, gravar, ler, mudar o nome, duplicar e apagar") {
  EngineUnderTest engine;
  const QJsonObject created = reply(engine.post("/api/scenes", R"({"command":"create","name":"Barra de Sábado"})"));
  const QString id = created["id"].toString();
  CHECK(id == "barra-de-sabado");
  CHECK(parseScene(engine.read("cenas/barra-de-sabado/scene.json")).width == 1920);      // a resolução do motor, por omissão

  CHECK(engine.post("/api/scenes", QStringLiteral(R"({"command":"save","id":"%1","scene":%2})").arg(id, sceneJson(id))).status == 200);
  const QJsonObject read = engine.getJson("/api/scene?id=" + id);
  CHECK(read["nodes"].toArray().size() == 2);
  CHECK(read["nodes"][0]["editor"]["in"]["preset"].toString() == "fade");                  // o que o editor guarda para si volta
  bool listed = false;
  for (const auto& entry : engine.getJson("/api/scenes")["scenes"].toArray())
    if (entry.toObject()["id"].toString() == id) { listed = true; CHECK(entry.toObject()["width"].toInt() == 1920); CHECK(entry.toObject()["fields"].toArray().size() == 1); }
  CHECK(listed);

  // Uma cena gravada pelo editor vai para o ar como qualquer outra.
  CHECK(engine.post("/api/playout", QStringLiteral(R"({"command":"play","scene":"%1","fields":{"f0":"Rui"}})").arg(id)).status == 200);
  engine.waitForState(10, "hold");
  CHECK(engine.post("/api/clear", "").status == 200);

  CHECK(engine.post("/api/scenes", QStringLiteral(R"({"command":"rename","id":"%1","name":"Barra larga"})").arg(id)).status == 200);
  CHECK(engine.getJson("/api/scene?id=" + id)["name"].toString() == "Barra larga");
  const QString copy = reply(engine.post("/api/scenes", QStringLiteral(R"({"command":"duplicate","id":"%1"})").arg(id)))["id"].toString();
  CHECK(copy == "barra-larga-copia");
  CHECK(engine.getJson("/api/scene?id=" + copy)["nodes"].toArray().size() == 2);
  CHECK(engine.post("/api/scenes", QStringLiteral(R"({"command":"delete","id":"%1"})").arg(copy)).status == 200);
  CHECK(engine.get("/api/scene?id=" + copy).status == 404);
  CHECK(std::filesystem::exists(engine.workspacePath() / "lixo"));

  // O que não serve é recusado e nada muda.
  CHECK(engine.post("/api/scenes", QStringLiteral(R"({"command":"save","id":"%1","scene":{"format":"smartcg.scene","version":1,"id":"x","nodes":[{"id":"a","kind":"nada"}]}})").arg(id)).status == 422);
  CHECK(engine.getJson("/api/scene?id=" + id)["nodes"].toArray().size() == 2);
  CHECK(engine.post("/api/scenes", R"({"command":"save","id":"nao-existe","scene":{}})").status == 404);
  CHECK(engine.post("/api/scenes", R"({"command":"delete","id":"../.."})").status == 400);
  CHECK(engine.post("/api/scenes", R"({"command":"create"})").status == 400);
  CHECK(engine.post("/api/scenes", R"({"command":"inventado"})").status == 400);
  CHECK(engine.post("/api/scenes", "{").status == 400);
  CHECK(engine.get("/api/scene?id=../..").status == 400);
}

TEST_CASE("API do editor: o rascunho vê-se no palco, devolve as caixas e não toca no que está no ar") {
  EngineUnderTest engine;
  CHECK(engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo"})").status == 200);
  engine.waitForState(10, "hold");
  const QByteArray program = engine.get("/api/program.png?width=320").body, emptyStage = engine.get("/api/editor.png?width=320").body;
  CHECK(emptyStage.startsWith("\x89PNG"));

  const HttpResult shown = engine.post("/api/editor", QStringLiteral(R"({"command":"show","id":"oraculo-de-exemplo","scene":%1,"fields":{"f0":"Ana"},"segment":"hold","t":0})").arg(sceneJson("oraculo-de-exemplo")));
  REQUIRE(shown.status == 200);
  const QJsonObject r = reply(shown);
  CHECK(r["width"].toInt() == 1920); CHECK(r["height"].toInt() == 1080);
  REQUIRE(r["nodes"].toArray().size() == 2);
  CHECK(r["nodes"][0]["id"].toString() == "barra"); CHECK(r["nodes"][0]["width"].toDouble() == 1100);
  CHECK(r["nodes"][1]["id"].toString() == "nome"); CHECK(r["nodes"][1]["width"].toDouble() > 50);
  REQUIRE(waitUntil([&] { return engine.get("/api/editor.png?width=320").body != emptyStage; }, 3.0));
  CHECK(engine.get("/api/program.png?width=320").body == program);
  CHECK(engine.getJson("/api/state")["layers"].toArray().size() == 1);
  CHECK(engine.read("cenas/oraculo-de-exemplo/scene.json").find("\"Barra\"") == std::string::npos);   // mostrar não grava

  CHECK(engine.post("/api/editor", QStringLiteral(R"({"command":"show","id":"oraculo-de-exemplo","scene":%1,"segment":"meio"})").arg(sceneJson("oraculo-de-exemplo"))).status == 400);
  CHECK(engine.post("/api/editor", R"({"command":"show","id":"oraculo-de-exemplo","scene":{"format":"smartcg.scene","version":1,"id":"x","nodes":[{"id":"a","kind":"nada"}]}})").status == 422);
  CHECK(engine.post("/api/editor", R"({"command":"show","id":"oraculo-de-exemplo"})").status == 400);
  CHECK(engine.post("/api/editor", R"({"command":"inventado"})").status == 400);
  CHECK(engine.post("/api/editor", R"({"command":"clear"})").status == 200);
  REQUIRE(waitUntil([&] { return engine.get("/api/editor.png?width=320").body == emptyStage; }, 3.0));
}

TEST_CASE("gravar uma cena refaz a antevisão do item que a usa") {
  EngineUnderTest engine;
  CHECK(engine.post("/api/rundown", R"({"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"Ana"}})").status == 200);
  REQUIRE(waitUntil([&] { return engine.get("/api/preview.png?width=320").body.size() > 100; }, 3.0));
  QThread::msleep(200);
  const QByteArray before = engine.get("/api/preview.png?width=320").body;
  // A cena passa a ter o nome muito mais à direita.
  CHECK(engine.post("/api/scenes", QStringLiteral(R"({"command":"save","id":"oraculo-de-exemplo","scene":%1})").arg(sceneJson("oraculo-de-exemplo", 900))).status == 200);
  REQUIRE(waitUntil([&] { return engine.get("/api/preview.png?width=320").body != before; }, 3.0));
}

TEST_CASE("API dos presets: listar, criar uma cena a partir de um deles e recusar o que não existe") {
  EngineUnderTest engine;
  CHECK(engine.shutdownAndWait() == 0);
  engine.write("presets/meu-oraculo/scene.json", sceneJson("meu-oraculo").toStdString());
  engine.write("presets/meu-oraculo/preset.json", R"({"category":"Do meu canal","description":"O meu."})");
  engine.startWith({"--library", QStringLiteral(BIBLIOTECA_DIR), "--output", "null:50"});

  const QJsonObject listed = engine.getJson("/api/presets");
  const QJsonArray presets = listed["presets"].toArray();
  REQUIRE(presets.size() >= 17);
  QJsonObject classic, mine;
  for (const auto& entry : presets) {
    if (entry.toObject()["id"].toString() == "biblioteca/barra-classica") classic = entry.toObject();
    if (entry.toObject()["id"].toString() == "meus/meu-oraculo") mine = entry.toObject();
  }
  CHECK(classic["name"].toString() == "Barra clássica");
  CHECK(classic["category"].toString() == "Oráculos");
  CHECK_FALSE(classic["description"].toString().isEmpty());
  CHECK(classic["width"].toInt() == 1920);
  CHECK(classic["user"].toBool() == false);
  CHECK(classic["fields"].toArray().size() == 2);                       // Nome e Cargo
  CHECK(classic["scene"].toObject()["nodes"].toArray().size() == 4);    // para o Studio desenhar a miniatura
  CHECK(mine["category"].toString() == "Do meu canal");
  CHECK(mine["user"].toBool() == true);

  // Uma cena nova a partir do preset: fica na lista de cenas, com os campos do preset, e vai para o ar.
  const HttpResult made = engine.post("/api/scenes", R"({"command":"create","preset":"biblioteca/barra-classica","name":"Oráculo do Jogo"})");
  REQUIRE(made.status == 200);
  const QString id = reply(made)["id"].toString();
  CHECK(id == "oraculo-do-jogo");
  const QJsonObject scene = engine.getJson("/api/scene?id=" + id);
  CHECK(scene["name"].toString() == "Oráculo do Jogo");
  CHECK(scene["id"].toString() == id);
  CHECK(scene["fields"].toArray().size() == 2);
  CHECK(engine.post("/api/playout", QStringLiteral(R"({"command":"play","scene":"%1","fields":{"f0":"Rui"}})").arg(id)).status == 200);
  engine.waitForState(10, "hold");
  CHECK(engine.post("/api/clear", "").status == 200);
  // O preset do utilizador também serve, e sem nome fica com o do preset.
  const QString fromMine = reply(engine.post("/api/scenes", R"({"command":"create","preset":"meus/meu-oraculo"})"))["id"].toString();
  CHECK(engine.getJson("/api/scene?id=" + fromMine)["name"].toString() == "Barra");

  CHECK(engine.post("/api/scenes", R"({"command":"create","preset":"biblioteca/nao-existe","name":"X"})").status == 404);
  CHECK(engine.post("/api/scenes", R"({"command":"create","preset":"../..","name":"X"})").status == 400);
  CHECK(engine.post("/api/scenes", R"({"command":"create","preset":7,"name":"X"})").status == 400);
}
