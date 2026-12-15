#include <doctest/doctest.h>

#include <smartcg/core/mos.h>

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

#include <string>
#include <vector>

#include "engine_helpers.h"

using namespace smartcg;

namespace {

int freeTcpPort() {
  QTcpServer probe;
  REQUIRE(probe.listen(QHostAddress(QHostAddress::LocalHost), 0));
  return probe.serverPort();
}

// Um sistema de redação a falar com o motor: manda uma mensagem na codificação pedida e espera pela resposta.
class Ncs {
 public:
  Ncs(int port, MosEncoding encoding) : encoding_(encoding) {
    socket_.setProxy(QNetworkProxy::NoProxy);
    socket_.connectToHost(QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port));
    REQUIRE(waitUntil([&] { return socket_.state() == QAbstractSocket::ConnectedState; }, 5.0));
  }
  // A resposta em UTF-8; vazio se o motor não respondeu.
  std::string ask(const std::string& xml, double seconds = 5.0) {
    const std::string bytes = mosFromUtf8(xml, encoding_);
    socket_.write(bytes.data(), static_cast<qint64>(bytes.size()));
    std::vector<std::string> replies;
    waitUntil([&] {
      const QByteArray in = socket_.readAll();
      for (const std::string& m : reader_.feed(std::string_view(in.constData(), static_cast<std::size_t>(in.size())))) replies.push_back(m);
      return !replies.empty();
    }, seconds);
    return replies.empty() ? std::string() : replies.front();
  }
  bool closedByPeer() { return waitUntil([&] { return socket_.state() == QAbstractSocket::UnconnectedState; }, 3.0); }

 private:
  QTcpSocket socket_;
  MosEncoding encoding_;
  MosStreamReader reader_;
};

std::string mos(const std::string& body) { return "<mos><mosID>smartcg.mos</mosID><ncsID>enps</ncsID><messageID>7</messageID>" + body + "</mos>"; }
std::string item(const std::string& id, const std::string& f0) {
  return "<item><itemID>" + id + "</itemID><objID>oraculo-de-exemplo</objID><mosPayload><scene>oraculo-de-exemplo</scene><field id=\"f0\">" + f0 +
         "</field></mosPayload></item>";
}
std::string story(const std::string& id, const std::string& items) { return "<story><storyID>" + id + "</storyID><storySlug>" + id + "</storySlug>" + items + "</story>"; }

QStringList openTexts(EngineUnderTest& engine) {
  QStringList texts;
  for (const auto& entry : engine.getJson("/api/rundown")["items"].toArray()) texts << entry.toObject()["fields"].toObject()["f0"].toString();
  return texts;
}

void enable(EngineUnderTest& engine, int upper, int lower, const std::string& extra = "") {
  engine.write("mos.json", R"({"enabled":true,"upperPort":)" + std::to_string(upper) + R"(,"lowerPort":)" + std::to_string(lower) + extra + "}");
}

}  // namespace

TEST_CASE("API do MOS: sem mos.json está desligado e nada escuta") {
  EngineUnderTest engine;
  const QJsonObject status = engine.getJson("/api/mos");
  CHECK(status["enabled"].toBool() == false);
  CHECK(status["upper"].toObject()["listening"].toBool() == false);
  CHECK(status["lower"].toObject()["listening"].toBool() == false);
  CHECK(status["alignments"].toArray().isEmpty());
  CHECK(engine.post("/api/mos", R"({"command":"inventado"})").status == 400);
  CHECK(engine.post("/api/mos", "lixo").status == 400);
}

TEST_CASE("MOS de ponta a ponta: um NCS em UTF-16 e outro em UTF-8 montam e mudam o alinhamento") {
  EngineUnderTest engine;
  const int upper = freeTcpPort();
  const int lower = freeTcpPort();
  enable(engine, upper, lower);
  const auto reloaded = engine.post("/api/mos", R"({"command":"reload"})");
  REQUIRE(reloaded.status == 200);
  REQUIRE(engine.getJson("/api/mos")["upper"].toObject()["listening"].toBool());
  CHECK(engine.getJson("/api/mos")["lower"].toObject()["listening"].toBool());

  Ncs enps(upper, MosEncoding::Utf16BE);
  CHECK(enps.ask(mos("<heartbeat><time>2026-12-15T15:00:00</time></heartbeat>")).find("<heartbeat>") != std::string::npos);
  CHECK(enps.ask(mos("<reqMachInfo/>")).find("<listMachInfo>") != std::string::npos);
  const std::string created = enps.ask(mos("<roCreate><roID>R1</roID><roSlug>Jornal das 20</roSlug>" + story("S1", item("I1", "Ana Café") + item("I2", "Bruno")) +
                                           "</roCreate>"));
  CHECK(created.find("<roStatus>OK</roStatus>") != std::string::npos);

  // Aparece como um alinhamento do projeto "MOS", sem nada no ar.
  const QJsonObject projects = engine.getJson("/api/projects");
  QString projectId, rundownId;
  for (const auto& p : projects["projects"].toArray())
    if (p.toObject()["name"].toString() == "MOS") {
      projectId = p.toObject()["id"].toString();
      // O projeto novo traz o seu alinhamento vazio; o do NCS é o que tem o nome do roSlug.
      for (const auto& r : p.toObject()["rundowns"].toArray())
        if (r.toObject()["name"].toString() == "Jornal das 20") {
          rundownId = r.toObject()["id"].toString();
          CHECK(r.toObject()["items"].toInt() == 2);
        }
    }
  REQUIRE(!projectId.isEmpty());
  REQUIRE(!rundownId.isEmpty());
  CHECK(engine.getJson("/api/state")["layers"].toArray().isEmpty());

  // O operador abre-o; o que o NCS manda depois muda-o à vista.
  REQUIRE(engine.post("/api/projects", QStringLiteral(R"({"command":"open","project":"%1","rundown":"%2"})").arg(projectId, rundownId)).status == 200);
  CHECK(openTexts(engine) == QStringList({"Ana Café", "Bruno"}));
  Ncs inews(upper, MosEncoding::Utf8);
  CHECK(inews.ask(mos("<roStoryAppend><roID>R1</roID>" + story("S2", item("I3", "Carla")) + "</roStoryAppend>")).find("<roStatus>OK</roStatus>") != std::string::npos);
  CHECK(openTexts(engine) == QStringList({"Ana Café", "Bruno", "Carla"}));
  CHECK(inews.ask(mos("<roStoryDelete><roID>R1</roID><storyID>S1</storyID></roStoryDelete>")).find("<roStatus>OK</roStatus>") != std::string::npos);
  CHECK(openTexts(engine) == QStringList({"Carla"}));

  // Um erro volta como NACK com o motivo, e não mexe em nada.
  const std::string nack = inews.ask(mos("<roStoryAppend><roID>NAO</roID>" + story("S9", item("I9", "x")) + "</roStoryAppend>"));
  CHECK(nack.find("roCreate") != std::string::npos);
  CHECK(nack.find("<roStatus>OK</roStatus>") == std::string::npos);
  CHECK(openTexts(engine) == QStringList({"Carla"}));

  const QJsonObject status = engine.getJson("/api/mos");
  CHECK(status["alignments"].toArray().size() == 1);
  CHECK(status["rejected"].toInt() >= 1);
  CHECK(status["events"].toArray()[0].toObject()["result"].toString().contains("roCreate"));
}

TEST_CASE("MOS: a porta dos objetos só responde a batimentos e identificação") {
  EngineUnderTest engine;
  const int upper = freeTcpPort();
  const int lower = freeTcpPort();
  enable(engine, upper, lower);
  REQUIRE(engine.post("/api/mos", R"({"command":"reload"})").status == 200);
  Ncs ncs(lower, MosEncoding::Utf16LE);
  CHECK(ncs.ask(mos("<heartbeat><time>x</time></heartbeat>")).find("<heartbeat>") != std::string::npos);
  const std::string refused = ncs.ask(mos("<roCreate><roID>R1</roID>" + story("S1", item("I1", "Ana")) + "</roCreate>"));
  CHECK(refused.find(std::to_string(upper)) != std::string::npos);
  CHECK(engine.getJson("/api/mos")["alignments"].toArray().isEmpty());
}

TEST_CASE("MOS: só o NCS autorizado em mos.json pode mexer, e o mapa sobrevive ao reinício") {
  EngineUnderTest engine;
  const int upper = freeTcpPort();
  const int lower = freeTcpPort();
  enable(engine, upper, lower, R"(,"ncsIDs":["enps"])");
  REQUIRE(engine.post("/api/mos", R"({"command":"reload"})").status == 200);
  {
    Ncs stranger(upper, MosEncoding::Utf8);
    const std::string refused = stranger.ask("<mos><mosID>smartcg.mos</mosID><ncsID>intruso</ncsID><messageID>1</messageID><roCreate><roID>X</roID></roCreate></mos>");
    CHECK(refused.find("não está autorizado") != std::string::npos);
    CHECK(engine.getJson("/api/mos")["alignments"].toArray().isEmpty());
    Ncs enps(upper, MosEncoding::Utf8);
    REQUIRE(enps.ask(mos("<roCreate><roID>R1</roID>" + story("S1", item("I1", "Ana") + item("I2", "Bruno")) + "</roCreate>")).find("<roStatus>OK</roStatus>") !=
            std::string::npos);
  }
  engine.restart();
  REQUIRE(waitUntil([&] { return engine.getJson("/api/mos")["upper"].toObject()["listening"].toBool(); }, 5.0));
  CHECK(engine.getJson("/api/mos")["alignments"].toArray().size() == 1);   // lembra-se do alinhamento
  Ncs enps(upper, MosEncoding::Utf8);
  CHECK(enps.ask(mos("<roItemDelete><roID>R1</roID><storyID>S1</storyID><itemID>I1</itemID></roItemDelete>")).find("<roStatus>OK</roStatus>") != std::string::npos);
  const QJsonObject projects = engine.getJson("/api/projects");
  for (const auto& p : projects["projects"].toArray())
    if (p.toObject()["name"].toString() == "MOS")
      for (const auto& r : p.toObject()["rundowns"].toArray())
        if (r.toObject()["name"].toString() == "R1") CHECK(r.toObject()["items"].toInt() == 1);
}

TEST_CASE("MOS: lixo na ligação fecha-a sem afetar o motor") {
  EngineUnderTest engine;
  const int upper = freeTcpPort();
  enable(engine, upper, freeTcpPort());
  REQUIRE(engine.post("/api/mos", R"({"command":"reload"})").status == 200);
  {
    QTcpSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    socket.connectToHost(QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(upper));
    REQUIRE(waitUntil([&] { return socket.state() == QAbstractSocket::ConnectedState; }, 5.0));
    socket.write(QByteArray(5 * 1024 * 1024, 'x'));  // sem nunca fechar um <mos>
    socket.flush();
    CHECK(waitUntil([&] { return socket.state() == QAbstractSocket::UnconnectedState; }, 5.0));
  }
  CHECK(engine.get("/api/mos").status == 200);
  Ncs ncs(upper, MosEncoding::Utf8);
  CHECK(ncs.ask(mos("<heartbeat/>")).find("<heartbeat>") != std::string::npos);   // continua a atender
}
