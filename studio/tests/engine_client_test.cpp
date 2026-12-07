#include <QImage>
#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>

#include <memory>

#include "engine_client.h"
#include "fake_engine.h"

class EngineClientTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void recebeOEstadoPeloWebSocket();
  void playEnviaOPedidoCerto();
  void errosDoMotorChegamComoMensagem();
  void motorEmBaixoVoltaALigarSozinho();
  void playSemCamadaDeixaAEscolhaAoMotor();
  void osOutrosComandosVaoParaOSitioCerto();
  void cenasEEcrasChegamComoListas();
  void osPresetsChegamDoMotor();
  void motorCaladoDaUmaMensagemClara();
  void placasSdiESaidasPedidasChegam();
  void aplicarSaidasTemMaisTempoDoQueOsOutrosPedidos();
};

void EngineClientTest::recebeOEstadoPeloWebSocket() {
  FakeEngine fake; EngineClient client(fake.port()); QSignalSpy spy(&client, &EngineClient::stateChanged);
  fake.pushState(R"({"event":"state","layers":[{"layer":10,"scene":"oraculo","state":"hold","fields":{}}]})");
  QVERIFY(spy.wait(2000)); QCOMPARE(client.state()["layers"].toArray().size(), 1); QVERIFY(client.connected());
}

void EngineClientTest::playEnviaOPedidoCerto() {
  FakeEngine fake; EngineClient client(fake.port());
  client.play("oraculo", 12, {{"f0", "Ana"}}); QVERIFY(fake.waitForRequest(2000));
  QCOMPARE(fake.lastPath(), "/api/playout"); QCOMPARE(fake.lastBody()["command"].toString(), "play");
  QCOMPARE(fake.lastBody()["layer"].toInt(), 12); QCOMPARE(fake.lastBody()["fields"]["f0"].toString(), "Ana");
}

void EngineClientTest::errosDoMotorChegamComoMensagem() {
  FakeEngine fake; fake.failNextWith(422, R"({"error":"a cena tem uma imagem em falta"})");
  EngineClient client(fake.port()); QSignalSpy spy(&client, &EngineClient::requestFailed);
  client.play("x", 1, {}); QVERIFY(spy.wait(2000)); QCOMPARE(spy[0][0].toString(), "a cena tem uma imagem em falta");
}

void EngineClientTest::motorEmBaixoVoltaALigarSozinho() {
  auto fake = std::make_unique<FakeEngine>(); int port = fake->port(); EngineClient client(port);
  QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 2000); fake.reset(); QTRY_VERIFY_WITH_TIMEOUT(!client.connected(), 3000);
  FakeEngine again(port); QTRY_VERIFY_WITH_TIMEOUT(client.connected(), 5000);
}

void EngineClientTest::playSemCamadaDeixaAEscolhaAoMotor() {
  FakeEngine fake; EngineClient client(fake.port());
  client.play("oraculo", 0, {}); QVERIFY(fake.waitForRequest(2000));
  QVERIFY(!fake.lastBody().contains("layer"));                 // camada 0 = a da cena: não vai no pedido
  QCOMPARE(fake.lastBody()["scene"].toString(), QString("oraculo"));
}

void EngineClientTest::osOutrosComandosVaoParaOSitioCerto() {
  FakeEngine fake; EngineClient client(fake.port());
  client.stop(7); QVERIFY(fake.waitForRequest(2000));
  QCOMPARE(fake.lastPath(), QString("/api/playout")); QCOMPARE(fake.lastBody()["command"].toString(), QString("stop")); QCOMPARE(fake.lastBody()["layer"].toInt(), 7);
  client.clearAll(); QTRY_COMPARE_WITH_TIMEOUT(fake.lastPath(), QString("/api/clear"), 2000);
  QSignalSpy applied(&client, &EngineClient::outputsApplied);
  client.setOutputs(QJsonArray{QJsonObject{{"display", 2}, {"content", "key"}}});
  QVERIFY(applied.wait(2000));
  QCOMPARE(fake.lastPath(), QString("/api/outputs")); QCOMPARE(fake.lastBody()["outputs"][0]["content"].toString(), QString("key"));
  client.shutdown(); QTRY_COMPARE_WITH_TIMEOUT(fake.lastPath(), QString("/api/shutdown"), 2000);
}

void EngineClientTest::cenasEEcrasChegamComoListas() {
  FakeEngine fake; EngineClient client(fake.port());
  QSignalSpy scenes(&client, &EngineClient::scenesReceived); QSignalSpy displays(&client, &EngineClient::displaysReceived);
  client.requestScenes(); client.requestDisplays();
  QTRY_COMPARE_WITH_TIMEOUT(scenes.count(), 1, 2000); QTRY_COMPARE_WITH_TIMEOUT(displays.count(), 1, 2000);
  QCOMPARE(scenes[0][0].toJsonArray()[0].toObject()["name"].toString(), QString("Oráculo"));
  QCOMPARE(displays[0][0].toJsonArray()[0].toObject()["index"].toInt(), 1);
}

void EngineClientTest::osPresetsChegamDoMotor() {
  FakeEngine fake; EngineClient client(fake.port());
  fake.setPresets(R"({"presets":[{"id":"biblioteca/barra","name":"Barra"}]})");
  QJsonObject reply;
  client.requestPresets([&](const QJsonObject& r) { reply = r; });
  QTRY_VERIFY_WITH_TIMEOUT(!reply.isEmpty(), 2000);
  QCOMPARE(reply["presets"].toArray()[0].toObject()["id"].toString(), QString("biblioteca/barra"));
  QCOMPARE(fake.lastPath(), QString("/api/presets"));
}

void EngineClientTest::motorCaladoDaUmaMensagemClara() {
  int port = 0;
  { FakeEngine fake; port = fake.port(); }                      // já não há ninguém nesta porta
  EngineClient client(port); QSignalSpy spy(&client, &EngineClient::requestFailed);
  client.stop(3); QVERIFY(spy.wait(5000));
  QVERIFY(spy[0][0].toString().contains("motor"));
  QVERIFY(!client.connected());
  QSignalSpy program(&client, &EngineClient::programReceived);
  const int failuresBefore = spy.count();
  client.requestProgram(320); QTest::qWait(500);
  QCOMPARE(program.count(), 0); QCOMPARE(spy.count(), failuresBefore);   // a antevisão falha em silêncio: não enche o ecrã de avisos
}

void EngineClientTest::placasSdiESaidasPedidasChegam() {
  FakeEngine fake; EngineClient client(fake.port());
  fake.setSdi(R"j({"available":true,"reason":"","devices":[{"index":1,"name":"DeckLink Duo 2 (1)","model":"DeckLink Duo 2","id":1001,"keyer":{"external":true,"internal":true},"reference":true,"formats":["1080i50"]}]})j");
  fake.setOutputs(R"({"outputs":[{"sdi":1,"id":1001,"format":"1080i50","keyer":"external","alpha":"premultiplied","queue":4}]})");
  QSignalSpy sdi(&client, &EngineClient::sdiReceived); QSignalSpy outputs(&client, &EngineClient::outputsReceived);
  client.requestSdi(); client.requestOutputs();
  QTRY_COMPARE_WITH_TIMEOUT(sdi.count(), 1, 2000); QTRY_COMPARE_WITH_TIMEOUT(outputs.count(), 1, 2000);
  QCOMPARE(sdi[0][0].toJsonObject()["available"].toBool(), true);
  QCOMPARE(sdi[0][0].toJsonObject()["devices"].toArray()[0].toObject()["name"].toString(), QString("DeckLink Duo 2 (1)"));
  QCOMPARE(outputs[0][0].toJsonArray()[0].toObject()["queue"].toInt(), 4);
}

void EngineClientTest::aplicarSaidasTemMaisTempoDoQueOsOutrosPedidos() {
  // Abrir uma placa SDI pode demorar vários segundos (mudar o perfil, ligar a saída): o Studio não pode desistir antes.
  QVERIFY(EngineClient::timeoutFor(QStringLiteral("/api/outputs")) >= 15000);
  QCOMPARE(EngineClient::timeoutFor(QStringLiteral("/api/playout")), 3000);
  QCOMPARE(EngineClient::timeoutFor(QStringLiteral("/api/state")), 3000);
}

QTEST_GUILESS_MAIN(EngineClientTest)
#include "engine_client_test.moc"
