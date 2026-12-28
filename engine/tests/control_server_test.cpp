#include <doctest/doctest.h>
#include <smartcg/core/journal.h>

#include "engine_helpers.h"

using namespace smartcg;

TEST_CASE("API: cena inválida ou com imagem em falta é recusada e o que está no ar não muda") {
  EngineUnderTest engine;                                     // motor completo em WARP, saída simulada, porta livre
  CHECK(engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo"})").status == 200);
  engine.waitForState(10, "hold");
  engine.write("cenas/estragada/scene.json", "{");
  engine.write("cenas/sem-imagem/scene.json", sceneWithNodes(R"({"id":"i","kind":"image","file":"assets/falta.png","width":10,"height":10})"));
  CHECK(engine.post("/api/playout", R"({"command":"play","scene":"estragada","layer":10})").status == 422);
  CHECK(engine.post("/api/playout", R"({"command":"play","scene":"sem-imagem","layer":10})").status == 422);
  CHECK(engine.post("/api/playout", R"({"command":"play","scene":"nao-existe"})").status == 404);
  CHECK(engine.post("/api/playout", "lixo").status == 400);
  auto state = engine.getJson("/api/state"); CHECK(state["layers"][0]["scene"] == "oraculo-de-exemplo"); CHECK(state["layers"][0]["state"] == "hold");
}

TEST_CASE("API: ciclo completo, WebSocket e diário") {
  EngineUnderTest engine; auto ws = engine.openWebSocket();
  engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo","layer":12,"fields":{"f0":"Ana"}})");
  CHECK(ws.waitForEvent([](const QJsonObject& e) { return e["layers"].toArray().size() == 1; }, 2.0));
  engine.waitForState(12, "hold");
  CHECK(parseJournal(engine.read("estado/no-ar.json")).at(0).layer == 12);
  CHECK(engine.getJson("/api/scenes")["scenes"][0]["fields"][0]["title"] == "Nome");
  CHECK(engine.get("/api/program.png?width=320").body.startsWith("\x89PNG"));
  engine.post("/api/playout", R"({"command":"stop","layer":12})"); engine.waitForEmpty();
  CHECK(parseJournal(engine.read("estado/no-ar.json")).empty());
  CHECK(engine.post("/api/clear", "").status == 200);
}

TEST_CASE("as saídas aplicadas ficam gravadas e voltam num novo arranque") {
  EngineUnderTest engine; int primary = engine.getJson("/api/displays")["displays"][0]["index"].toInt();
  CHECK(engine.post("/api/outputs", QString(R"({"outputs":[{"display":%1,"content":"key"}]})").arg(primary)).status == 200);
  CHECK(engine.getJson("/api/state")["outputs"][0]["content"] == "key");
  engine.restart();                                            // mesma pasta de trabalho, sem --output
  CHECK(engine.getJson("/api/state")["outputs"][0]["content"] == "key");
  CHECK(engine.post("/api/outputs", R"({"outputs":[{"display":99,"content":"fill"}]})").status == 422);
}

TEST_CASE("porta ocupada: sai com o código 2") {
  QTcpServer blocker; REQUIRE(blocker.listen(QHostAddress::LocalHost)); 
  CHECK(runEngineProcess({"--workspace", tempDir(), "--port", QString::number(blocker.serverPort())}) == 2);
}

TEST_CASE("linha de comandos: versão, argumentos errados e pasta impossível") {
  QByteArray output;
  CHECK(runEngineProcess({"--version"}, &output) == 0); CHECK(output.trimmed() == "0.10.0");
  CHECK(runEngineProcess({"--voar"}) == 2);
  CHECK(runEngineProcess({"--workspace", "?:/pasta/impossivel"}) == 2);
}

TEST_CASE("API: update muda os campos sem reanimar; estado, cenas e ecrãs têm a forma publicada") {
  EngineUnderTest engine;
  CHECK(engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo","fields":[{"field":"f0","value":"Ana"}]})").status == 200);
  engine.waitForState(10, "hold");
  CHECK(engine.post("/api/playout", R"({"command":"update","layer":10,"fields":{"f0":"Rui"}})").status == 200);
  REQUIRE(waitUntil([&] { return engine.getJson("/api/state")["layers"][0]["fields"]["f0"].toString() == "Rui"; }, 2.0));
  CHECK(engine.stateOf(10) == "hold");
  const auto state = engine.getJson("/api/state");
  CHECK(state["name"].toString() == "Smart CG Pro"); CHECK(state["version"].toString() == "0.10.0"); CHECK(state["maxLayers"].toInt() == 20);
  CHECK(state["resolution"]["width"].toInt() == 1920); CHECK(state["fps"].toDouble() == doctest::Approx(50).epsilon(0.1));
  CHECK(state["outputs"][0]["status"].toString() == "ok"); CHECK(state["frames"]["dropped"].toInt() == 0);
  auto scene = engine.getJson("/api/scenes")["scenes"][0];
  CHECK(scene["id"].toString() == "oraculo-de-exemplo"); CHECK(scene["defaultLayer"].toInt() == 10); CHECK(scene["fields"][1]["default"].toString() == "Diretora de Produção");
  auto display = engine.getJson("/api/displays")["displays"][0];
  CHECK(display["index"].toInt() == 1); CHECK(display["width"].toInt() >= 640); CHECK(display["refreshHz"].toDouble() >= 23);
  CHECK(engine.get("/api/nao-existe").status == 404);
  CHECK(engine.post("/api/outputs", R"({"outputs":[{"display":1,"content":"chave"}]})").status == 422);
  CHECK(engine.post("/api/outputs", "lixo").status == 400);
  CHECK(engine.get("/api/program.png?width=999999").status == 200);       // largura fora dos limites: ajusta-se, não falha
}

TEST_CASE("depois de morto à força, o motor repõe o que estava no ar, já em permanência") {
  EngineUnderTest engine;
  engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo","layer":10,"fields":{"f0":"Ana"}})");
  engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo","layer":12,"fields":{"f0":"Rui"}})");
  engine.waitForState(10, "hold"); engine.waitForState(12, "hold");
  engine.killAndRestart();
  auto layers = engine.getJson("/api/state")["layers"].toArray();        // a primeira resposta já tem tudo, sem passar por "in"
  REQUIRE(layers.size() == 2);
  CHECK(layers[0].toObject()["state"].toString() == "hold"); CHECK(layers[0].toObject()["fields"].toObject()["f0"].toString() == "Ana");
  CHECK(layers[1].toObject()["state"].toString() == "hold"); CHECK(layers[1].toObject()["fields"].toObject()["f0"].toString() == "Rui");
}

TEST_CASE("fecho pedido: responde, sai com 0 e deixa o registo do dia na pasta de trabalho") {
  EngineUnderTest engine;
  CHECK(engine.shutdownAndWait() == 0);
  bool hasLog = false;
  for (const auto& entry : std::filesystem::directory_iterator(engine.workspacePath() / "registos"))
    hasLog = hasLog || entry.path().filename().string().starts_with("motor-");
  CHECK(hasLog);
  CHECK(std::filesystem::is_directory(engine.workspacePath() / "estado"));
}

TEST_CASE("fecho a pedido limpa o diário: ao reabrir, nada volta sozinho para o ar") {
  EngineUnderTest engine;
  engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo","fields":{"f0":"Ana"}})");
  engine.waitForState(10, "hold");
  CHECK(parseJournal(engine.read("estado/no-ar.json")).size() == 1);
  CHECK(engine.shutdownAndWait() == 0);
  CHECK(parseJournal(engine.read("estado/no-ar.json")).empty());         // quem fecha de propósito tira do ar
  engine.startAgain();
  CHECK(engine.getJson("/api/state")["layers"].toArray().isEmpty());
}

TEST_CASE("API: update só mexe nos campos que vêm no pedido; o estado diz o ecrã de cada saída") {
  EngineUnderTest engine;
  engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo","fields":{"f0":"João Ferreira","f1":"Realizador"}})");
  engine.waitForState(10, "hold");
  CHECK(engine.post("/api/playout", R"({"command":"update","layer":10,"fields":{"f0":"Ana Sousa"}})").status == 200);
  REQUIRE(waitUntil([&] { return engine.getJson("/api/state")["layers"][0]["fields"]["f0"].toString() == "Ana Sousa"; }, 2.0));
  CHECK(engine.getJson("/api/state")["layers"][0]["fields"]["f1"].toString() == "Realizador");
  CHECK(engine.getJson("/api/state")["outputs"][0]["display"].toInt() == 0);         // relógio interno: não é um ecrã
  const int primary = engine.getJson("/api/displays")["displays"][0]["index"].toInt();
  CHECK(engine.post("/api/outputs", QString(R"({"outputs":[{"display":%1,"content":"fill"}]})").arg(primary)).status == 200);
  CHECK(engine.getJson("/api/state")["outputs"][0]["display"].toInt() == primary);
  const std::string huge(3000, 'W');
  CHECK(engine.post("/api/playout", R"({"command":"update","layer":10,"fields":{"f0":")" + huge + R"("}})").status == 400);
}

TEST_CASE("API: páginas web de fora, tipos errados e pedidos estragados são recusados, e o motor continua") {
  EngineUnderTest engine;
  const auto status = [&](const QByteArray& request) { return engine.rawRequest(request).left(12); };
  const QByteArray body = R"({"command":"play","scene":"oraculo-de-exemplo"})";
  const auto post = [&](const QByteArray& extraHeaders, const QByteArray& type) {
    return "POST /api/playout HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: " + type + "\r\nContent-Length: " + QByteArray::number(body.size()) +
           "\r\n" + extraHeaders + "\r\n" + body;
  };
  CHECK(status(post("Origin: https://exemplo.pt\r\n", "application/json")) == "HTTP/1.1 403");    // página web de fora
  CHECK(status(post("", "text/plain")) == "HTTP/1.1 415");                                          // formulário de página web
  CHECK(status("POST /api/shutdown HTTP/1.1\r\nOrigin: https://exemplo.pt\r\nContent-Length: 0\r\n\r\n") == "HTTP/1.1 403");
  CHECK(status("OPTIONS /api/playout HTTP/1.1\r\nOrigin: https://exemplo.pt\r\n\r\n") == "HTTP/1.1 403");
  CHECK(engine.getJson("/api/state")["layers"].toArray().isEmpty());                                  // nada disto foi para o ar
  CHECK(status("isto nao e http\r\n\r\n") == "HTTP/1.1 400");
  CHECK(status("GET /api/playout HTTP/1.1\r\n\r\n") == "HTTP/1.1 405");
  CHECK(status("POST /api/playout HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n") == "HTTP/1.1 413");
  CHECK(status(post("Origin: http://127.0.0.1:8000\r\n", "application/json")) == "HTTP/1.1 200");  // página desta máquina: aceite
  engine.waitForState(10, "hold");
  CHECK(engine.get("/api/state").status == 200);
}

TEST_CASE("GET /api/sdi diz se há suporte para placas e porquê") {
  EngineUnderTest engine;
  const HttpResult r = engine.get("/api/sdi"); CHECK(r.status == 200);
  const QJsonObject j = QJsonDocument::fromJson(r.body).object();
  CHECK(j.contains("available")); CHECK(j["devices"].isArray());
  if (!j["available"].toBool()) { CHECK_FALSE(j["reason"].toString().isEmpty()); CHECK(j["devices"].toArray().isEmpty()); }
  else CHECK(j["reason"].toString().isEmpty());
}

TEST_CASE("pedir uma saída SDI que não se pode abrir devolve 422 com o motivo e mantém as saídas") {
  EngineUnderTest engine;
  const auto before = engine.getJson("/api/state")["outputs"].toArray();
  const HttpResult r = engine.post("/api/outputs", R"({"outputs":[{"sdi":9,"format":"1080i50"}]})");
  CHECK(r.status == 422); CHECK(QJsonDocument::fromJson(r.body).object()["error"].toString().size() > 5);
  CHECK(engine.post("/api/outputs", R"({"outputs":[{"sdi":1,"format":"8k"}]})").status == 422);
  CHECK(engine.post("/api/outputs", R"({"outputs":[{"nada":1}]})").status == 400);
  CHECK(engine.getJson("/api/state")["outputs"].toArray() == before);
  CHECK(engine.getJson("/api/state")["outputs"][0]["kind"].toString() == "clock");
}

TEST_CASE("linha de comandos: --list-sdi escreve as placas ou o motivo e sai com 0") {
  QByteArray out;
  CHECK(runEngineProcess({"--list-sdi"}, &out) == 0);
  CHECK(out.trimmed().size() > 5);
}

TEST_CASE("uma saída SDI pedida na linha de comandos que não abre não impede o motor de arrancar") {
  EngineUnderTest engine;
  engine.shutdownAndWait();
  // Sem placa (ou com a placa 9 em falta) fica o relógio interno e o motivo vai para o registo.
  engine.startWith({"--output", "sdi:9:1080i50"});
  CHECK(engine.getJson("/api/state")["outputs"][0]["kind"].toString() == "clock");
}

TEST_CASE("GET /api/outputs devolve as saídas pedidas, tal como se gravam") {
  EngineUnderTest engine;
  CHECK(engine.getJson("/api/outputs")["outputs"].toArray().isEmpty());            // arrancou só com o relógio
  const int primary = engine.getJson("/api/displays")["displays"][0]["index"].toInt();
  CHECK(engine.post("/api/outputs", QString(R"({"outputs":[{"display":%1,"content":"key"}]})").arg(primary)).status == 200);
  const QJsonArray outputs = engine.getJson("/api/outputs")["outputs"].toArray();
  REQUIRE(outputs.size() == 1);
  CHECK(outputs[0].toObject()["display"].toInt() == primary); CHECK(outputs[0].toObject()["content"].toString() == "key");
}

TEST_CASE("API: os osciloscópios do programa") {
  EngineUnderTest engine;
  engine.post("/api/playout", R"({"command":"play","scene":"oraculo-de-exemplo","layer":10})");
  engine.waitForState(10, "hold");
  for (const char* mode : {"waveform", "parade", "vector"}) {
    const auto reply = engine.get(QString("/api/scope.png?mode=%1&width=400").arg(mode).toUtf8().constData());
    CHECK(reply.status == 200);
    CHECK(reply.body.startsWith("\x89PNG"));
  }
  CHECK(engine.get("/api/scope.png").status == 200);                   // sem pedido: forma de onda
  CHECK(engine.get("/api/scope.png?mode=histograma").status == 400);
  CHECK(engine.get("/api/scope.png?width=999999").status == 200);      // largura fora dos limites: ajusta-se
}

TEST_CASE("API: a norma de cor de uma saída tem de ser conhecida") {
  EngineUnderTest engine;
  const int primary = engine.getJson("/api/displays")["displays"][0]["index"].toInt();
  const QByteArray bad = QStringLiteral(R"({"outputs":[{"display":%1,"content":"fill","color":"dolby"}]})").arg(primary).toUtf8();
  CHECK(engine.post("/api/outputs", bad).status == 422);
  const QByteArray badRange = QStringLiteral(R"({"outputs":[{"display":%1,"content":"fill","range":"larga"}]})").arg(primary).toUtf8();
  CHECK(engine.post("/api/outputs", badRange).status == 422);
}
