#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <QByteArray>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

#include <string>

#include "data_service.h"
#include "engine_helpers.h"

using namespace smartcg;
using json = nlohmann::json;

namespace {

// O caminho em UTF-8, como o fontes.json o leva (o generic_string() daria a página de códigos do Windows).
std::string winPath(const TempWorkspace& w, const std::string& name) { return w.qpath().toStdString() + "/" + name; }

std::string sourcesFor(const std::string& id, const std::string& kind, const std::string& location, int interval = 1) {
  return json({{"sources", json::array({json({{"id", id}, {"kind", kind}, {"location", location}, {"interval", interval}})})}}).dump();
}

json sourceStatus(const DataService& data, const std::string& id) {
  const json all = json::parse(data.statusJson(false));
  for (const json& s : all["sources"])
    if (s["id"] == id) return s;
  return json::object();
}

// Um servidor HTTP de brincar: responde a tudo com o estado, o tipo e o corpo que estiverem definidos.
class FakeHttp {
 public:
  FakeHttp() {
    REQUIRE(server_.listen(QHostAddress(QHostAddress::LocalHost), 0));
    QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this] {
      while (QTcpSocket* socket = server_.nextPendingConnection()) {
        ++requests;
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
          if (!socket->peek(8192).contains("\r\n\r\n")) return;
          socket->readAll();
          const QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: " + contentType + "\r\nContent-Length: " +
                                  QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n";
          socket->write(head + body);
          socket->disconnectFromHost();
        });
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
      }
    });
  }
  std::string url(const std::string& path = "/dados") const { return "http://127.0.0.1:" + std::to_string(server_.serverPort()) + path; }
  int status = 200;
  QByteArray contentType = "text/csv";
  QByteArray body;
  int requests = 0;

 private:
  QTcpServer server_;
};

}  // namespace

TEST_CASE("fontes: um ficheiro CSV lê-se ao arrancar e volta a ler-se quando muda") {
  TempWorkspace w;
  w.write("placar.csv", "casa,fora\nBenfica,Porto\n");
  w.write("fontes.json", sourcesFor("placar", "file", winPath(w, "placar.csv")));
  DataService data(w.path());
  int changes = 0;
  data.start();
  data.setOnChange([&] { ++changes; });
  CHECK(data.store().expand("{{placar.casa}} - {{placar.fora}}") == "Benfica - Porto");
  CHECK(sourceStatus(data, "placar")["state"] == "ok");

  w.write("placar.csv", "casa,fora\nSporting,Braga,extra\n");
  REQUIRE(waitUntil([&] { return changes > 0; }, 4.0));
  CHECK(data.store().expand("{{placar.casa}} - {{placar.fora}}") == "Sporting - Braga");
}

TEST_CASE("fontes: um ficheiro que desaparece guarda o último valor e diz o problema") {
  TempWorkspace w;
  w.write("placar.csv", "casa\nBenfica\n");
  w.write("fontes.json", sourcesFor("placar", "file", winPath(w, "placar.csv")));
  DataService data(w.path());
  data.start();
  std::filesystem::remove(w.path() / "placar.csv");
  REQUIRE(waitUntil([&] { return sourceStatus(data, "placar")["state"] == "error"; }, 4.0));
  CHECK(sourceStatus(data, "placar")["error"] == "o ficheiro não existe");
  CHECK(data.store().expand("{{placar.casa}}") == "Benfica");
  w.write("placar.csv", "casa\nPorto\n");
  REQUIRE(waitUntil([&] { return data.store().expand("{{placar.casa}}") == "Porto"; }, 4.0));
  CHECK(sourceStatus(data, "placar")["state"] == "ok");
}

TEST_CASE("fontes: um ficheiro que não se percebe fica em erro e não estraga o resto") {
  TempWorkspace w;
  w.write("mau.json", "{ isto nao");
  w.write("fontes.json", sourcesFor("mau", "file", winPath(w, "mau.json")));
  DataService data(w.path());
  data.start();
  CHECK(sourceStatus(data, "mau")["state"] == "error");
  CHECK(data.store().expand("[{{mau.x}}]") == "[]");
}

TEST_CASE("fontes: um ficheiro com mais de 2 MB recusa-se") {
  TempWorkspace w;
  w.write("grande.csv", "a\n" + std::string(2 * 1024 * 1024 + 10, 'x'));
  w.write("fontes.json", sourcesFor("grande", "file", winPath(w, "grande.csv")));
  DataService data(w.path());
  data.start();
  CHECK(sourceStatus(data, "grande")["state"] == "error");
  CHECK(sourceStatus(data, "grande")["error"] == "o ficheiro tem mais de 2 MB");
}

TEST_CASE("fontes: fontes.json mal feito diz os problemas e o que está bem funciona") {
  TempWorkspace w;
  w.write("ok.csv", "x\n1\n");
  w.write("fontes.json", json({{"sources", json::array({json({{"id", "Mau"}, {"kind", "file"}, {"location", "a.csv"}}),
                                                           json({{"id", "ok"}, {"kind", "file"}, {"location", winPath(w, "ok.csv")}})})}}).dump());
  DataService data(w.path());
  data.start();
  const json s = json::parse(data.statusJson(false));
  CHECK(s["problems"].size() == 1);
  CHECK(data.store().expand("{{ok.x}}") == "1");
}

TEST_CASE("fontes: um endereço http lê-se em segundo plano, e uma falha do servidor guarda o último valor") {
  TempWorkspace w;
  FakeHttp http;
  http.body = "casa\nBenfica\n";
  w.write("fontes.json", sourcesFor("folha", "url", http.url("/pub?output=csv")));
  DataService data(w.path());
  data.start();
  CHECK(data.store().expand("{{folha.casa}}").empty());                       // ainda não chegou: a rede não se espera
  REQUIRE(waitUntil([&] { return data.store().expand("{{folha.casa}}") == "Benfica"; }, 5.0));

  http.status = 500;
  REQUIRE(waitUntil([&] { return sourceStatus(data, "folha")["state"] == "error"; }, 5.0));
  CHECK(sourceStatus(data, "folha")["error"] == "o servidor respondeu 500");
  CHECK(data.store().expand("{{folha.casa}}") == "Benfica");

  http.status = 200;
  http.body = "casa\nSporting\n";
  REQUIRE(waitUntil([&] { return data.store().expand("{{folha.casa}}") == "Sporting"; }, 5.0));
}

TEST_CASE("fontes: o formato 'auto' deduz-se do tipo do conteúdo") {
  TempWorkspace w;
  FakeHttp http;
  http.contentType = "application/json";
  http.body = R"({"main":{"temp":21.5}})";
  w.write("fontes.json", sourcesFor("meteo", "url", http.url("/api/tempo")));
  DataService data(w.path());
  data.start();
  REQUIRE(waitUntil([&] { return data.store().expand("{{meteo.main.temp}}") == "21.5"; }, 5.0));
}

TEST_CASE("fontes: um servidor que não existe dá erro sem prender nada") {
  TempWorkspace w;
  w.write("fontes.json", sourcesFor("longe", "url", "http://127.0.0.1:1/dados"));
  DataService data(w.path());
  data.start();
  REQUIRE(waitUntil([&] { return sourceStatus(data, "longe")["state"] == "error"; }, 6.0));
}

TEST_CASE("fontes: reload tira as fontes que saíram e refresh lê já") {
  TempWorkspace w;
  w.write("a.csv", "x\n1\n");
  w.write("fontes.json", sourcesFor("a", "file", winPath(w, "a.csv"), 3600));
  DataService data(w.path());
  data.start();
  CHECK(data.store().expand("{{a.x}}") == "1");

  w.write("a.csv", "x\n2\n");
  CHECK(data.store().expand("{{a.x}}") == "1");        // o intervalo é longo: ainda não leu
  CHECK(data.refresh("a"));
  CHECK(data.store().expand("{{a.x}}") == "2");
  CHECK_FALSE(data.refresh("nao-existe"));

  w.write("fontes.json", "{}");
  data.reload();
  CHECK(data.store().expand("{{a.x}}").empty());
  CHECK(json::parse(data.statusJson(false))["sources"].empty());
}

TEST_CASE("fontes: com valores pedidos a API mostra a tabela") {
  TempWorkspace w;
  w.write("a.csv", "x\n1\n");
  w.write("fontes.json", sourcesFor("a", "file", winPath(w, "a.csv")));
  DataService data(w.path());
  data.start();
  const json s = json::parse(data.statusJson(true));
  CHECK(s["sources"][0]["values"]["x"] == "1");
  CHECK(s["sources"][0]["values"]["#"] == "1");
}
