#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>

#include <cstdint>
#include <string>
#include <vector>

#include "engine_helpers.h"
#include "links_service.h"

using namespace smartcg;
using json = nlohmann::json;

namespace {

int freeUdpPort() {
  QUdpSocket probe;
  REQUIRE(probe.bind(QHostAddress(QHostAddress::LocalHost), 0, QAbstractSocket::DontShareAddress));
  return probe.localPort();
}

int freeTcpPort() {
  QTcpServer probe;
  REQUIRE(probe.listen(QHostAddress(QHostAddress::LocalHost), 0));
  return probe.serverPort();
}

QByteArray padded(const std::string& text) {
  QByteArray b(text.data(), static_cast<qsizetype>(text.size()));
  b.append('\0');
  while (b.size() % 4 != 0) b.append('\0');
  return b;
}

// Uma mensagem OSC sem argumentos, ou com um real.
QByteArray osc(const std::string& address) { return padded(address) + padded(","); }
QByteArray oscFloat(const std::string& address, float value) {
  QByteArray b = padded(address) + padded(",f");
  std::uint32_t bits;
  std::memcpy(&bits, &value, 4);
  for (int shift = 24; shift >= 0; shift -= 8) b.append(static_cast<char>((bits >> shift) & 0xFF));
  return b;
}

QByteArray tslPacket(int address, int control) {
  QByteArray b(18, ' ');
  b[0] = static_cast<char>(0x80 + address);
  b[1] = static_cast<char>(control);
  return b;
}

struct Recorder {
  std::vector<std::string> actions;
  std::string failWith;  // se não for vazio, cada ação falha com isto
  LinksService::Executor executor() {
    return [this](const std::string& action) {
      actions.push_back(action);
      return failWith;
    };
  }
  json at(std::size_t i) const { return json::parse(actions.at(i)); }
};

void send(const QByteArray& datagram, int port) {
  QUdpSocket sender;
  sender.writeDatagram(datagram, QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port));
}

json status(const LinksService& links) { return json::parse(links.statusJson()); }

}  // namespace

TEST_CASE("ligações: sem ligacoes.json nada escuta") {
  TempWorkspace w;
  Recorder r;
  LinksService links(w.path(), r.executor());
  links.start();
  const json s = status(links);
  for (const char* name : {"osc", "rosstalk", "tally"}) {
    CHECK(s[name]["enabled"] == false);
    CHECK(s[name]["listening"] == false);
  }
  CHECK(s["events"].empty());
}

TEST_CASE("ligações: um disparo OSC chega ao executor e fica nos últimos eventos") {
  TempWorkspace w;
  const int port = freeUdpPort();
  w.write("ligacoes.json", json({{"osc", {{"enabled", true}, {"port", port}}}}).dump());
  Recorder r;
  LinksService links(w.path(), r.executor());
  links.start();
  send(osc("/smartcg/take"), port);
  REQUIRE(waitUntil([&] { return !r.actions.empty(); }, 3.0));
  CHECK(r.at(0) == json({{"command", "take"}}));
  const json s = status(links);
  CHECK(s["osc"]["listening"] == true);
  CHECK(s["osc"]["received"] == 1);
  CHECK(s["events"][0]["via"] == "osc");
  CHECK(s["events"][0]["what"] == "/smartcg/take");
  CHECK(s["events"][0]["result"] == "ok");
}

TEST_CASE("ligações: soltar o botão, lixo e endereços sem ligação não fazem nada, mas contam") {
  TempWorkspace w;
  const int port = freeUdpPort();
  w.write("ligacoes.json", json({{"osc", {{"enabled", true}, {"port", port}}}}).dump());
  Recorder r;
  LinksService links(w.path(), r.executor());
  links.start();
  send(oscFloat("/smartcg/take", 0.0f), port);      // soltar
  send(QByteArray("isto nao e OSC"), port);          // lixo
  send(osc("/outro/endereco"), port);                // ninguém responde
  send(osc("/smartcg/next"), port);                  // este sim
  REQUIRE(waitUntil([&] { return !r.actions.empty(); }, 3.0));
  CHECK(r.actions.size() == 1);
  CHECK(r.at(0)["command"] == "next");
  const json s = status(links);
  CHECK(s["osc"]["rejected"] == 1);
  CHECK(s["osc"]["ignored"] == 2);
}

TEST_CASE("ligações: quando o executor falha o motivo fica no evento e as ações seguintes não correm") {
  TempWorkspace w;
  const int port = freeUdpPort();
  w.write("ligacoes.json", json({{"osc", {{"enabled", true}, {"port", port}}},
                                  {"bindings", json::array({json({{"when", {{"osc", "/par"}}},
                                                                   {"do", json::array({{{"command", "toggle"}, {"item", "i1"}}, {{"command", "update"}, {"item", "i1"}}})}})})}}).dump());
  Recorder r;
  r.failWith = "esse item já não está no alinhamento";
  LinksService links(w.path(), r.executor());
  links.start();
  send(osc("/par"), port);
  REQUIRE(waitUntil([&] { return !r.actions.empty(); }, 3.0));
  QThread::msleep(50);
  QCoreApplication::processEvents();
  CHECK(r.actions.size() == 1);
  CHECK(status(links)["events"][0]["result"] == "esse item já não está no alinhamento");
}

TEST_CASE("ligações: RossTalk por TCP, aos bocados, com uma linha que não se percebe pelo meio") {
  TempWorkspace w;
  const int port = freeTcpPort();
  w.write("ligacoes.json", json({{"rosstalk", {{"enabled", true}, {"port", port}}},
                                  {"bindings", json::array({json({{"when", {{"rosstalk", "GPI 1"}}}, {"do", {{"command", "take"}}}}),
                                                            json({{"when", {{"rosstalk", "CC 1:2:3"}}}, {"do", {{"command", "key"}, {"key", "F2"}}}})})}}).dump());
  Recorder r;
  LinksService links(w.path(), r.executor());
  links.start();
  QTcpSocket client;
  client.connectToHost(QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port));
  REQUIRE(client.waitForConnected(3000));
  client.write("GP");
  client.flush();
  QThread::msleep(20);
  QCoreApplication::processEvents();
  client.write("I 1\r\nlixo\r\ncc 1:2:3\n");
  client.flush();
  REQUIRE(waitUntil([&] { return r.actions.size() >= 2; }, 3.0));
  CHECK(r.at(0)["command"] == "take");
  CHECK(r.at(1) == json({{"command", "key"}, {"key", "F2"}}));
  const json s = status(links);
  CHECK(s["rosstalk"]["connections"] == 1);
  CHECK(s["rosstalk"]["rejected"] == 1);
}

TEST_CASE("ligações: o tally só dispara nas mudanças, ao acender e ao apagar") {
  TempWorkspace w;
  const int port = freeUdpPort();
  w.write("ligacoes.json", json({{"tally", {{"enabled", true}, {"port", port}}},
                                  {"bindings", json::array({json({{"when", {{"tally", {{"source", 3}, {"state", "on"}}}}}, {"do", {{"command", "take"}, {"item", "i7"}}}}),
                                                            json({{"when", {{"tally", {{"source", 3}, {"state", "off"}}}}}, {"do", {{"command", "out"}, {"item", "i7"}}}})})}}).dump());
  Recorder r;
  LinksService links(w.path(), r.executor());
  links.start();
  send(tslPacket(3, 0), port);   // apagado à primeira: nada
  send(tslPacket(3, 1), port);   // acendeu
  send(tslPacket(3, 1), port);   // repetição
  send(tslPacket(3, 0), port);   // apagou
  REQUIRE(waitUntil([&] { return r.actions.size() >= 2; }, 3.0));
  QThread::msleep(50);
  QCoreApplication::processEvents();
  REQUIRE(r.actions.size() == 2);
  CHECK(r.at(0) == json({{"command", "take"}, {"item", "i7"}}));
  CHECK(r.at(1) == json({{"command", "out"}, {"item", "i7"}}));
}

TEST_CASE("ligações: uma porta ocupada diz porquê e não deita o motor abaixo") {
  TempWorkspace w;
  QTcpServer occupier;
  REQUIRE(occupier.listen(QHostAddress(QHostAddress::LocalHost), 0));
  w.write("ligacoes.json", json({{"rosstalk", {{"enabled", true}, {"port", static_cast<int>(occupier.serverPort())}}}}).dump());
  Recorder r;
  LinksService links(w.path(), r.executor());
  links.start();
  const json s = status(links);
  CHECK(s["rosstalk"]["enabled"] == true);
  CHECK(s["rosstalk"]["listening"] == false);
  CHECK_FALSE(s["rosstalk"]["error"].get<std::string>().empty());
}

TEST_CASE("ligações: um dilúvio de pacotes é todo tratado sem prender o fio") {
  TempWorkspace w;
  const int port = freeUdpPort();
  w.write("ligacoes.json", json({{"osc", {{"enabled", true}, {"port", port}}}}).dump());
  Recorder r;
  LinksService links(w.path(), r.executor());
  links.start();
  QUdpSocket sender;
  for (int i = 0; i < 600; ++i) {
    sender.writeDatagram(osc("/smartcg/next"), QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port));
    if (i % 50 == 49) QCoreApplication::processEvents();  // o buffer do sistema é finito: deixa-se o motor ir esvaziando
  }
  CHECK(waitUntil([&] { return r.actions.size() == 600; }, 5.0));
}

TEST_CASE("ligações: reload abre o que passou a estar ligado e um ficheiro estragado deixa tudo como estava") {
  TempWorkspace w;
  const int first = freeUdpPort();
  w.write("ligacoes.json", json({{"osc", {{"enabled", true}, {"port", first}}}}).dump());
  Recorder r;
  LinksService links(w.path(), r.executor());
  links.start();
  CHECK(status(links)["osc"]["listening"] == true);

  w.write("ligacoes.json", "isto nao e json");
  links.reload();
  CHECK(status(links)["osc"]["listening"] == true);                    // ficou como estava
  CHECK_FALSE(status(links)["problems"].empty());

  const int second = freeUdpPort();
  w.write("ligacoes.json", json({{"osc", {{"enabled", true}, {"port", second}}}}).dump());
  links.reload();
  CHECK(status(links)["osc"]["port"] == second);
  send(osc("/smartcg/clear"), second);
  REQUIRE(waitUntil([&] { return !r.actions.empty(); }, 3.0));
  CHECK(r.at(0)["command"] == "clear");

  w.write("ligacoes.json", "{}");
  links.reload();
  CHECK(status(links)["osc"]["listening"] == false);
}
