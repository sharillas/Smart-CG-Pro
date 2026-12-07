#include <doctest/doctest.h>

#include <QDir>
#include <QHostAddress>
#include <QUdpSocket>

#include <cstring>

#include "engine_helpers.h"

namespace {

int freeUdpPort() {
  QUdpSocket probe;
  REQUIRE(probe.bind(QHostAddress(QHostAddress::LocalHost), 0, QAbstractSocket::DontShareAddress));
  return probe.localPort();
}

QByteArray padded(const std::string& text) {
  QByteArray b(text.data(), static_cast<qsizetype>(text.size()));
  b.append('\0');
  while (b.size() % 4 != 0) b.append('\0');
  return b;
}

void sendOsc(const std::string& address, int port) {
  QUdpSocket sender;
  sender.writeDatagram(padded(address) + padded(","), QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port));
}

QString layerField(EngineUnderTest& engine, int layer, const char* field) {
  for (const auto& entry : engine.getJson("/api/state")["layers"].toArray())
    if (entry.toObject()["layer"].toInt() == layer) return entry.toObject()["fields"].toObject()[field].toString();
  return QStringLiteral("?");
}

std::string sources(const std::string& csv, int interval = 1) {
  return R"({"sources":[{"id":"placar","kind":"file","location":")" + csv + R"(","interval":)" + std::to_string(interval) + "}]}";
}

}  // namespace

TEST_CASE("API das ligações: sem ligacoes.json nem fontes.json está tudo desligado e vazio") {
  EngineUnderTest engine;
  const QJsonObject links = engine.getJson("/api/links");
  for (const char* name : {"osc", "rosstalk", "tally"}) {
    CHECK(links[name].toObject()["enabled"].toBool() == false);
    CHECK(links[name].toObject()["listening"].toBool() == false);
  }
  const QJsonObject data = engine.getJson("/api/data");
  CHECK(data["sources"].toArray().isEmpty());
  CHECK(engine.post("/api/links", R"({"command":"inventado"})").status == 400);
  CHECK(engine.post("/api/links", "lixo").status == 400);
  CHECK(engine.post("/api/data", R"({"command":"refresh","source":"nao-existe"})").status == 404);
  CHECK(engine.post("/api/data", R"({"command":"inventado"})").status == 400);
}

TEST_CASE("API do alinhamento: os comandos key e clear") {
  EngineUnderTest engine;
  REQUIRE(engine.post("/api/rundown", R"({"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"Ana"},"key":"F3"})").status == 200);
  CHECK(engine.post("/api/rundown", R"({"command":"key","key":"F9"})").status == 404);
  CHECK(engine.post("/api/rundown", R"({"command":"key","key":"X1"})").status == 400);
  CHECK(engine.post("/api/rundown", R"({"command":"key","key":"F3"})").status == 200);
  engine.waitForState(10, "hold");
  CHECK(engine.post("/api/rundown", R"({"command":"key","key":"F3"})").status == 200);  // a mesma tecla tira
  engine.waitForEmpty();
  REQUIRE(engine.post("/api/rundown", R"({"command":"key","key":"F3"})").status == 200);
  engine.waitForState(10, "hold");
  CHECK(engine.post("/api/rundown", R"({"command":"clear"})").status == 200);
  engine.waitForEmpty();
}

TEST_CASE("fontes e ligações de ponta a ponta: o CSV muda o que está no ar e o OSC tira-o") {
  EngineUnderTest engine;
  const std::string csv = QDir::fromNativeSeparators(QString::fromStdWString(engine.workspacePath().wstring())).toStdString() + "/placar.csv";
  engine.write("placar.csv", "casa,fora\nBenfica,Porto\n");
  const int oscPort = freeUdpPort();
  engine.write("fontes.json", sources(csv));
  engine.write("ligacoes.json", R"({"osc":{"enabled":true,"port":)" + std::to_string(oscPort) + "}}");
  engine.restart();

  REQUIRE(waitUntil([&] { return engine.getJson("/api/data")["sources"].toArray()[0].toObject()["state"].toString() == "ok"; }, 5.0));
  CHECK(engine.getJson("/api/data?values=1")["sources"].toArray()[0].toObject()["values"].toObject()["casa"].toString() == "Benfica");
  CHECK(engine.getJson("/api/links")["osc"].toObject()["listening"].toBool() == true);

  REQUIRE(engine.post("/api/rundown", R"({"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"{{placar.casa}}"}})").status == 200);
  // O item guarda o modelo; o que vai para o ar já leva o valor.
  CHECK(engine.getJson("/api/rundown")["items"].toArray()[0].toObject()["fields"].toObject()["f0"].toString() == "{{placar.casa}}");
  REQUIRE(engine.post("/api/rundown", R"({"command":"take"})").status == 200);
  engine.waitForState(10, "hold");
  CHECK(layerField(engine, 10, "f0") == "Benfica");

  // O ficheiro muda e o que está no ar acompanha, sem ninguém pedir.
  engine.write("placar.csv", "casa,fora\nSporting,Braga,extra\n");
  REQUIRE(waitUntil([&] { return layerField(engine, 10, "f0") == "Sporting"; }, 8.0));
  CHECK(engine.getJson("/api/rundown")["items"].toArray()[0].toObject()["fields"].toObject()["f0"].toString() == "{{placar.casa}}");

  // Um disparo OSC tira tudo do ar, e fica nos últimos eventos.
  sendOsc("/smartcg/clear", oscPort);
  engine.waitForEmpty();
  const QJsonObject links = engine.getJson("/api/links");
  CHECK(links["osc"].toObject()["received"].toInt() == 1);
  CHECK(links["events"].toArray()[0].toObject()["what"].toString() == "/smartcg/clear");
  CHECK(links["events"].toArray()[0].toObject()["result"].toString() == "ok");
}

TEST_CASE("API das ligações: reload abre o que o ficheiro passou a pedir, sem reiniciar o motor") {
  EngineUnderTest engine;
  const int oscPort = freeUdpPort();
  CHECK(engine.getJson("/api/links")["osc"].toObject()["listening"].toBool() == false);
  engine.write("ligacoes.json", R"({"osc":{"enabled":true,"port":)" + std::to_string(oscPort) + "}}");
  CHECK(engine.post("/api/links", R"({"command":"reload"})").status == 200);
  CHECK(engine.getJson("/api/links")["osc"].toObject()["listening"].toBool() == true);

  REQUIRE(engine.post("/api/rundown", R"({"command":"add","scene":"oraculo-de-exemplo","fields":{"f0":"Ana"}})").status == 200);
  sendOsc("/smartcg/take", oscPort);
  engine.waitForState(10, "hold");

  engine.write("ligacoes.json", "isto não é JSON");
  CHECK(engine.post("/api/links", R"({"command":"reload"})").status == 200);
  const QJsonObject links = engine.getJson("/api/links");
  CHECK(links["osc"].toObject()["listening"].toBool() == true);  // ficou como estava
  CHECK_FALSE(links["problems"].toArray().isEmpty());
}
