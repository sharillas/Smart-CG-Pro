#include <QComboBox>
#include <QJsonDocument>
#include <QLabel>
#include <QSpinBox>
#include <QtTest>

#include "fake_engine.h"
#include "outputs_page.h"

namespace {

QJsonObject json(const char* text) { return QJsonDocument::fromJson(text).object(); }

const char* kOneCard = R"j({"available":true,"reason":"","devices":[{"index":1,"name":"DeckLink Duo 2 (1)","model":"DeckLink Duo 2","id":1001,
  "keyer":{"external":true,"internal":true},"reference":true,"formats":["1080p50","1080i50"]}]})j";

// A página ligada a um motor a fingir, com as peças da secção SDI à mão.
struct Rig {
  FakeEngine fake;
  EngineClient client{fake.port()};
  OutputsPage page{&client};

  QComboBox* combo(const char* name) { return page.findChild<QComboBox*>(QString::fromLatin1(name)); }
  QLabel* label(const char* name) { return page.findChild<QLabel*>(QString::fromLatin1(name)); }
  QSpinBox* queue() { return page.findChild<QSpinBox*>(QStringLiteral("sdiQueue")); }
  void choose(const char* name, const QString& data) {
    QComboBox* box = combo(name);
    const int index = box->findData(data);
    QVERIFY2(index >= 0, qPrintable(QStringLiteral("não há \"%1\" em %2").arg(data, QString::fromLatin1(name))));
    box->setCurrentIndex(index);
  }
  QJsonObject sdiOutput() {
    const QJsonArray outputs = page.selectedOutputs();
    for (const auto& entry : outputs)
      if (entry.toObject().contains(QStringLiteral("sdi"))) return entry.toObject();
    return {};
  }
};

}  // namespace

class OutputsPageTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void asPecasExistem();
  void semControlador();
  void semSuporteNaCompilacao();
  void semPlacas();
  void comPlaca();
  void aplicarEnviaASaidaSdi();
  void keyerInternoFixaOAlfa();
  void placaSoComKeyerExternoNaoOfereceInterno();
  void mostraOEstado();
  void saidaPerdidaDizOQueFazer();
  void asSaidasPedidasPreenchemASecao();
  void oQueOOperadorEscolheuNaoEDesfeitoPeloEstado();
  void naoUsarNaoEnviaSdi();
  void aplicarMandaEcrasEPlacaNoMesmoPedido();
  void aSaidaSdiPedidaQueNaoAbriuFicaEscolhidaEDizPorque();
  void semListaDePlacasAplicarNaoFechaASaidaSdiAtiva();
  void normaDeCorENormalPorOmissao();
  void sdiEnviaNormaEGamaSoQuandoMudam();
  void hdrNaPlacaAvisaDos8Bits();
  void asSaidasPedidasTrazemANormaEAGama();
  void ecraComKeyNaoTemNormaDeCor();
  void ecraEnviaNormaEGamaQuandoMudam();
  void oEstadoAcertaANormaDoEcraAtivo();
  void osciloscopioPedeAoMotorEMostraAImagem();
  void osciloscopioDesligadoNaoPede();
};

void OutputsPageTest::asPecasExistem() {
  Rig rig;
  for (const char* name : {"sdiDevice", "sdiFormat", "sdiKeyer", "sdiAlpha"}) QVERIFY2(rig.combo(name), name);
  QVERIFY(rig.queue()); QVERIFY(rig.label("sdiNotice")); QVERIFY(rig.label("sdiStatus"));
  QCOMPARE(rig.queue()->minimum(), 2); QCOMPARE(rig.queue()->maximum(), 6); QCOMPARE(rig.queue()->value(), 3);
  QVERIFY(!rig.combo("sdiDevice")->isEnabled());                       // enquanto não se souber que placas há
}

void OutputsPageTest::semControlador() {
  Rig rig; rig.page.showSdi(json(R"({"available":false,"reason":"driver-missing","devices":[]})"));
  QVERIFY(!rig.combo("sdiDevice")->isEnabled()); QVERIFY(!rig.combo("sdiFormat")->isEnabled());
  QVERIFY(rig.label("sdiNotice")->text().contains(QStringLiteral("Desktop Video")));
  QVERIFY(rig.sdiOutput().isEmpty());
}

void OutputsPageTest::semSuporteNaCompilacao() {
  Rig rig; rig.page.showSdi(json(R"({"available":false,"reason":"not-built","devices":[]})"));
  QVERIFY(!rig.combo("sdiDevice")->isEnabled());
  QVERIFY(rig.label("sdiNotice")->text().contains(QStringLiteral("não inclui suporte")));
}

void OutputsPageTest::semPlacas() {
  Rig rig; rig.page.showSdi(json(R"({"available":true,"reason":"","devices":[]})"));
  QVERIFY(!rig.combo("sdiDevice")->isEnabled());
  QVERIFY(rig.label("sdiNotice")->text().contains(QStringLiteral("Nenhuma placa")));
}

void OutputsPageTest::comPlaca() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  QVERIFY(rig.combo("sdiDevice")->isEnabled());
  QCOMPARE(rig.combo("sdiDevice")->count(), 2);                         // "Não usar" + a placa
  QCOMPARE(rig.combo("sdiDevice")->itemText(1), QStringLiteral("DeckLink Duo 2 (1)"));
  QVERIFY(!rig.combo("sdiFormat")->isEnabled());                        // sem placa escolhida não há o que escolher
  rig.combo("sdiDevice")->setCurrentIndex(1);
  QVERIFY(rig.combo("sdiFormat")->isEnabled());
  QCOMPARE(rig.combo("sdiFormat")->count(), 2); QCOMPARE(rig.combo("sdiKeyer")->count(), 2);
  QVERIFY(rig.label("sdiNotice")->text().contains(QStringLiteral("SDI 1 = key")));
}

void OutputsPageTest::aplicarEnviaASaidaSdi() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.combo("sdiDevice")->setCurrentIndex(1);
  rig.choose("sdiFormat", QStringLiteral("1080i50")); rig.choose("sdiKeyer", QStringLiteral("external")); rig.choose("sdiAlpha", QStringLiteral("straight"));
  rig.queue()->setValue(4);
  const QJsonObject o = rig.sdiOutput();
  QCOMPARE(o["sdi"].toInt(), 1); QCOMPARE(o["id"].toInteger(), 1001); QCOMPARE(o["format"].toString(), QStringLiteral("1080i50"));
  QCOMPARE(o["keyer"].toString(), QStringLiteral("external")); QCOMPARE(o["alpha"].toString(), QStringLiteral("straight")); QCOMPARE(o["queue"].toInt(), 4);
}

void OutputsPageTest::keyerInternoFixaOAlfa() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.combo("sdiDevice")->setCurrentIndex(1);
  rig.choose("sdiAlpha", QStringLiteral("straight")); rig.choose("sdiKeyer", QStringLiteral("internal"));
  QVERIFY(!rig.combo("sdiAlpha")->isEnabled());
  QCOMPARE(rig.sdiOutput()["alpha"].toString(), QStringLiteral("premultiplied")); QCOMPARE(rig.sdiOutput()["keyer"].toString(), QStringLiteral("internal"));
  QVERIFY(rig.label("sdiNotice")->text().contains(QStringLiteral("entra")));   // os cabos do keyer interno são outros
  rig.choose("sdiKeyer", QStringLiteral("external"));
  QVERIFY(rig.combo("sdiAlpha")->isEnabled());
}

void OutputsPageTest::placaSoComKeyerExternoNaoOfereceInterno() {
  Rig rig;
  rig.page.showSdi(json(R"({"available":true,"reason":"","devices":[{"index":1,"name":"Outra","model":"Outra","id":5,"keyer":{"external":true,"internal":false},"reference":false,"formats":["1080p50"]}]})"));
  rig.combo("sdiDevice")->setCurrentIndex(1);
  QCOMPARE(rig.combo("sdiKeyer")->count(), 1); QCOMPARE(rig.sdiOutput()["keyer"].toString(), QStringLiteral("external"));
  QVERIFY(!rig.label("sdiNotice")->text().contains(QStringLiteral("SDI 1 = key")));   // a indicação dos conectores é só para a Duo 2 e a Quad 2
}

void OutputsPageTest::mostraOEstado() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.page.showActive(json(R"({"outputs":[{"kind":"sdi","device":1,"format":"1080i50","status":"ok","reference":"unlocked","late":2,"dropped":1,"content":"fill+key-straight","name":"DeckLink Duo 2 (1) · 1080i50 · key externo","display":0}]})"));
  QCOMPARE(rig.label("sdiStatus")->text(), QStringLiteral("Referência: livre · Atrasados: 2 · Perdidos: 1"));
  QCOMPARE(rig.combo("sdiDevice")->currentIndex(), 1);                  // a secção acompanha o que está mesmo ativo
  QCOMPARE(rig.combo("sdiFormat")->currentData().toString(), QStringLiteral("1080i50"));
  QCOMPARE(rig.combo("sdiAlpha")->currentData().toString(), QStringLiteral("straight"));
  rig.page.showActive(json(R"({"outputs":[{"kind":"sdi","device":1,"format":"1080i50","status":"ok","reference":"locked","late":0,"dropped":0,"content":"fill+key","name":"x","display":0}]})"));
  QCOMPARE(rig.label("sdiStatus")->text(), QStringLiteral("Referência: presa · Atrasados: 0 · Perdidos: 0"));
  rig.page.showActive(json(R"({"outputs":[{"kind":"clock","device":0,"format":"","status":"ok","reference":"","late":0,"dropped":0,"content":"fill","name":"relógio","display":0}]})"));
  QCOMPARE(rig.label("sdiStatus")->text(), QStringLiteral("Sem saída SDI ativa."));
  QCOMPARE(rig.combo("sdiDevice")->currentIndex(), 0);
}

void OutputsPageTest::saidaPerdidaDizOQueFazer() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.page.showActive(json(R"({"outputs":[{"kind":"sdi","device":1,"format":"1080i50","status":"perdida","reference":"","late":0,"dropped":9,"content":"fill+key","name":"x","display":0}]})"));
  QVERIFY(rig.label("sdiStatus")->text().contains(QStringLiteral("PERDIDA")));
  QVERIFY(rig.label("sdiStatus")->text().contains(QStringLiteral("volte a aplicar")));
}

void OutputsPageTest::asSaidasPedidasPreenchemASecao() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.page.showApplied(QJsonDocument::fromJson(R"([{"display":1,"content":"fill"},{"sdi":1,"id":1001,"format":"1080p50","keyer":"internal","alpha":"premultiplied","queue":5}])").array());
  QCOMPARE(rig.combo("sdiDevice")->currentIndex(), 1);
  QCOMPARE(rig.combo("sdiFormat")->currentData().toString(), QStringLiteral("1080p50"));
  QCOMPARE(rig.combo("sdiKeyer")->currentData().toString(), QStringLiteral("internal"));
  QCOMPARE(rig.queue()->value(), 5);
  // O estado a seguir (a mesma saída, ativa) não desfaz o keyer nem a fila, que só as saídas pedidas sabem.
  rig.page.showActive(json(R"({"outputs":[{"kind":"sdi","device":1,"format":"1080p50","status":"ok","reference":"locked","late":0,"dropped":0,"content":"fill+key","name":"x","display":0}]})"));
  QCOMPARE(rig.combo("sdiKeyer")->currentData().toString(), QStringLiteral("internal")); QCOMPARE(rig.queue()->value(), 5);
}

void OutputsPageTest::oQueOOperadorEscolheuNaoEDesfeitoPeloEstado() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.combo("sdiDevice")->setCurrentIndex(1);
  rig.page.markSdiTouched();                                            // como se o operador tivesse mexido
  rig.page.showActive(json(R"({"outputs":[{"kind":"clock","device":0,"format":"","status":"ok","reference":"","late":0,"dropped":0,"content":"fill","name":"relógio","display":0}]})"));
  QCOMPARE(rig.combo("sdiDevice")->currentIndex(), 1);
  rig.page.showSdi(json(kOneCard));                                     // voltar a listar as placas também não
  QCOMPARE(rig.combo("sdiDevice")->currentIndex(), 1);
}

void OutputsPageTest::naoUsarNaoEnviaSdi() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.combo("sdiDevice")->setCurrentIndex(1); rig.combo("sdiDevice")->setCurrentIndex(0);
  QVERIFY(rig.sdiOutput().isEmpty());
  QVERIFY(!rig.combo("sdiFormat")->isEnabled());
}

void OutputsPageTest::aplicarMandaEcrasEPlacaNoMesmoPedido() {
  Rig rig; rig.fake.setSdi(kOneCard);                                   // antes de a página perguntar ao motor
  QTRY_VERIFY_WITH_TIMEOUT(rig.client.connected(), 3000);
  QTRY_COMPARE_WITH_TIMEOUT(rig.combo("sdiDevice")->count(), 2, 3000);  // a página pediu as placas ao ligar-se
  rig.combo("sdiDevice")->setCurrentIndex(1);
  rig.page.applyNow();
  QTRY_COMPARE_WITH_TIMEOUT(rig.fake.lastPostBody()["outputs"].toArray().size(), 1, 2000);
  const QJsonObject sent = rig.fake.lastPostBody()["outputs"].toArray()[0].toObject();
  QCOMPARE(sent["sdi"].toInt(), 1); QCOMPARE(sent["format"].toString(), QStringLiteral("1080p50")); QCOMPARE(sent["queue"].toInt(), 3);
}

void OutputsPageTest::aSaidaSdiPedidaQueNaoAbriuFicaEscolhidaEDizPorque() {
  // O motor arrancou e a placa gravada não abriu: o operador tem de ver porquê e poder tentar outra vez.
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.page.showApplied(QJsonDocument::fromJson(R"([{"sdi":1,"id":1001,"format":"1080i50","keyer":"external","alpha":"premultiplied","queue":3}])").array());
  rig.page.showActive(json(R"j({"outputs":[{"kind":"clock","device":0,"format":"","status":"ok","reference":"","late":0,"dropped":0,"content":"fill","name":"relógio","display":0}],
    "outputProblems":["placa SDI 1: não consegui ligar a saída de vídeo: a placa pode estar a ser usada por outro programa (0x80070005)"]})j"));
  QCOMPARE(rig.combo("sdiDevice")->currentIndex(), 1);                  // continua escolhida: "Aplicar saídas" tenta outra vez
  QVERIFY(rig.label("sdiStatus")->text().contains(QStringLiteral("outro programa")));
  QVERIFY(rig.label("sdiStatus")->text().contains(QStringLiteral("Aplicar saídas")));
  QCOMPARE(rig.sdiOutput()["format"].toString(), QStringLiteral("1080i50"));
  QVERIFY(rig.page.findChild<QLabel*>(QStringLiteral("activeOutputs"))->text().contains(QStringLiteral("NÃO ABRIU")));
}

void OutputsPageTest::semListaDePlacasAplicarNaoFechaASaidaSdiAtiva() {
  // Se a lista de placas ainda não chegou (ou o pedido falhou), aplicar outra coisa não pode tirar o SDI do ar.
  Rig rig;
  rig.page.showApplied(QJsonDocument::fromJson(R"([{"sdi":1,"id":1001,"format":"1080i50","keyer":"internal","alpha":"premultiplied","queue":5}])").array());
  rig.page.showActive(json(R"({"outputs":[{"kind":"sdi","device":1,"format":"1080i50","status":"ok","reference":"locked","late":0,"dropped":0,"content":"fill+key","name":"x","display":0}]})"));
  const QJsonObject kept = rig.sdiOutput();
  QCOMPARE(kept["sdi"].toInt(), 1); QCOMPARE(kept["id"].toInteger(), 1001); QCOMPARE(kept["keyer"].toString(), QStringLiteral("internal")); QCOMPARE(kept["queue"].toInt(), 5);
  rig.page.showSdi(json(kOneCard));                                     // quando a lista chega, a secção fica com a placa certa
  QCOMPARE(rig.combo("sdiDevice")->currentIndex(), 1); QCOMPARE(rig.queue()->value(), 5);
}

void OutputsPageTest::normaDeCorENormalPorOmissao() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  QCOMPARE(rig.combo("sdiColor")->count(), 4); QCOMPARE(rig.combo("sdiRange")->count(), 2);
  QVERIFY(!rig.combo("sdiColor")->isEnabled());                         // sem placa escolhida não há o que escolher
  rig.combo("sdiDevice")->setCurrentIndex(1);
  QVERIFY(rig.combo("sdiColor")->isEnabled()); QVERIFY(rig.combo("sdiRange")->isEnabled());
  QCOMPARE(rig.combo("sdiColor")->currentData().toString(), QStringLiteral("rec709"));
  QCOMPARE(rig.combo("sdiRange")->currentData().toString(), QStringLiteral("full"));
}

void OutputsPageTest::sdiEnviaNormaEGamaSoQuandoMudam() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.combo("sdiDevice")->setCurrentIndex(1);
  QVERIFY(!rig.sdiOutput().contains(QStringLiteral("color"))); QVERIFY(!rig.sdiOutput().contains(QStringLiteral("range")));
  rig.choose("sdiColor", QStringLiteral("rec2020")); rig.choose("sdiRange", QStringLiteral("legal"));
  QCOMPARE(rig.sdiOutput()["color"].toString(), QStringLiteral("rec2020")); QCOMPARE(rig.sdiOutput()["range"].toString(), QStringLiteral("legal"));
  rig.choose("sdiColor", QStringLiteral("rec709"));
  QVERIFY(!rig.sdiOutput().contains(QStringLiteral("color")));
  QCOMPARE(rig.sdiOutput()["range"].toString(), QStringLiteral("legal"));
}

void OutputsPageTest::hdrNaPlacaAvisaDos8Bits() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.combo("sdiDevice")->setCurrentIndex(1);
  QVERIFY(rig.label("sdiColorNote")->isHidden());
  rig.choose("sdiColor", QStringLiteral("pq"));
  QVERIFY(!rig.label("sdiColorNote")->isHidden());
  QVERIFY(rig.label("sdiColorNote")->text().contains(QStringLiteral("8 bits")));
  QVERIFY(rig.label("sdiColorNote")->text().contains(QStringLiteral("PQ")));
  rig.choose("sdiColor", QStringLiteral("hlg"));
  QVERIFY(rig.label("sdiColorNote")->text().contains(QStringLiteral("HLG")));
  rig.choose("sdiColor", QStringLiteral("rec2020"));                   // Rec. 2020 é só uma gama de cores mais larga: sem aviso
  QVERIFY(rig.label("sdiColorNote")->isHidden());
}

void OutputsPageTest::asSaidasPedidasTrazemANormaEAGama() {
  Rig rig; rig.page.showSdi(json(kOneCard));
  rig.page.showApplied(QJsonDocument::fromJson(R"([{"sdi":1,"id":1001,"format":"1080p50","keyer":"external","alpha":"premultiplied","queue":3,"color":"hlg","range":"legal"}])").array());
  QCOMPARE(rig.combo("sdiColor")->currentData().toString(), QStringLiteral("hlg"));
  QCOMPARE(rig.combo("sdiRange")->currentData().toString(), QStringLiteral("legal"));
  // Uma saída gravada sem estes campos volta ao normal, e não fica com o que estava antes.
  rig.page.showApplied(QJsonDocument::fromJson(R"([{"sdi":1,"id":1001,"format":"1080p50","keyer":"external","alpha":"premultiplied","queue":3}])").array());
  QCOMPARE(rig.combo("sdiColor")->currentData().toString(), QStringLiteral("rec709"));
  QCOMPARE(rig.combo("sdiRange")->currentData().toString(), QStringLiteral("full"));
}

namespace {
struct DisplayBoxes {
  QComboBox *signal = nullptr, *color = nullptr, *range = nullptr;
};
DisplayBoxes displayBoxes(QWidget* page, int display) {
  DisplayBoxes found;
  for (QComboBox* box : page->findChildren<QComboBox*>()) {
    if (box->accessibleName() == QStringLiteral("Sinal do ecrã %1").arg(display)) found.signal = box;
    if (box->accessibleName() == QStringLiteral("Norma de cor do ecrã %1").arg(display)) found.color = box;
    if (box->accessibleName() == QStringLiteral("Gama do ecrã %1").arg(display)) found.range = box;
  }
  return found;
}
}  // namespace

void OutputsPageTest::ecraComKeyNaoTemNormaDeCor() {
  Rig rig;
  QTRY_VERIFY_WITH_TIMEOUT(rig.client.connected(), 3000);
  QTRY_VERIFY_WITH_TIMEOUT(displayBoxes(&rig.page, 1).signal != nullptr, 3000);
  const DisplayBoxes boxes = displayBoxes(&rig.page, 1);
  QVERIFY(boxes.color && boxes.range);
  QVERIFY(!boxes.color->isEnabled()); QVERIFY(!boxes.range->isEnabled());   // "Nada": nada a converter
  boxes.signal->setCurrentIndex(boxes.signal->findData(QStringLiteral("fill")));
  QVERIFY(boxes.color->isEnabled()); QVERIFY(boxes.range->isEnabled());
  boxes.signal->setCurrentIndex(boxes.signal->findData(QStringLiteral("key")));
  QVERIFY(!boxes.color->isEnabled()); QVERIFY(boxes.range->isEnabled());    // o key só leva gama, nunca norma de cor
}

void OutputsPageTest::ecraEnviaNormaEGamaQuandoMudam() {
  Rig rig;
  QTRY_VERIFY_WITH_TIMEOUT(rig.client.connected(), 3000);
  QTRY_VERIFY_WITH_TIMEOUT(displayBoxes(&rig.page, 1).signal != nullptr, 3000);
  DisplayBoxes boxes = displayBoxes(&rig.page, 1);
  boxes.signal->setCurrentIndex(boxes.signal->findData(QStringLiteral("fill")));
  QJsonArray outputs = rig.page.selectedOutputs();
  QCOMPARE(outputs.size(), 1);
  QVERIFY(!outputs[0].toObject().contains(QStringLiteral("color"))); QVERIFY(!outputs[0].toObject().contains(QStringLiteral("range")));
  boxes.color->setCurrentIndex(boxes.color->findData(QStringLiteral("pq")));
  boxes.range->setCurrentIndex(boxes.range->findData(QStringLiteral("legal")));
  outputs = rig.page.selectedOutputs();
  QCOMPARE(outputs[0].toObject()["display"].toInt(), 1); QCOMPARE(outputs[0].toObject()["content"].toString(), QStringLiteral("fill"));
  QCOMPARE(outputs[0].toObject()["color"].toString(), QStringLiteral("pq")); QCOMPARE(outputs[0].toObject()["range"].toString(), QStringLiteral("legal"));
  boxes.signal->setCurrentIndex(boxes.signal->findData(QStringLiteral("key")));   // no key a norma não segue, mesmo escolhida
  outputs = rig.page.selectedOutputs();
  QVERIFY(!outputs[0].toObject().contains(QStringLiteral("color"))); QCOMPARE(outputs[0].toObject()["range"].toString(), QStringLiteral("legal"));
}

void OutputsPageTest::oEstadoAcertaANormaDoEcraAtivo() {
  Rig rig;
  QTRY_VERIFY_WITH_TIMEOUT(rig.client.connected(), 3000);
  QTRY_VERIFY_WITH_TIMEOUT(displayBoxes(&rig.page, 1).signal != nullptr, 3000);
  rig.page.showActive(json(R"({"outputs":[{"kind":"display","device":0,"format":"","status":"ok","reference":"","late":0,"dropped":0,"content":"fill","name":"Ecrã 1","display":1,"color":"rec2020","range":"legal"}]})"));
  DisplayBoxes boxes = displayBoxes(&rig.page, 1);
  QCOMPARE(boxes.signal->currentData().toString(), QStringLiteral("fill"));
  QCOMPARE(boxes.color->currentData().toString(), QStringLiteral("rec2020")); QCOMPARE(boxes.range->currentData().toString(), QStringLiteral("legal"));
  // O que o operador já mexeu não é desfeito pelo estado seguinte.
  boxes.color->setCurrentIndex(boxes.color->findData(QStringLiteral("hlg")));
  QMetaObject::invokeMethod(boxes.color, "activated", Q_ARG(int, boxes.color->currentIndex()));
  rig.page.showActive(json(R"({"outputs":[{"kind":"display","device":0,"format":"","status":"ok","reference":"","late":0,"dropped":0,"content":"fill","name":"Ecrã 1","display":1,"color":"rec2020","range":"legal"}]})"));
  QCOMPARE(boxes.color->currentData().toString(), QStringLiteral("hlg"));
}

void OutputsPageTest::osciloscopioPedeAoMotorEMostraAImagem() {
  Rig rig;
  QTRY_VERIFY_WITH_TIMEOUT(rig.client.connected(), 3000);
  QCOMPARE(rig.combo("scopeMode")->count(), 4);
  QCOMPARE(rig.combo("scopeMode")->currentData().toString(), QStringLiteral("waveform"));
  rig.page.refreshScope();
  QTRY_VERIFY_WITH_TIMEOUT(!rig.fake.scopeQueries().isEmpty(), 3000);
  QVERIFY(rig.fake.scopeQueries().last().contains(QStringLiteral("mode=waveform")));
  QVERIFY(rig.fake.scopeQueries().last().contains(QStringLiteral("width=640")));
  QLabel* view = rig.label("scopeView");
  QTRY_VERIFY_WITH_TIMEOUT(!view->pixmap(Qt::ReturnByValue).isNull(), 3000);
  rig.choose("scopeMode", QStringLiteral("vector"));                    // trocar de modo pede logo o novo
  QTRY_VERIFY_WITH_TIMEOUT(rig.fake.scopeQueries().last().contains(QStringLiteral("mode=vector")), 3000);
  QVERIFY(rig.fake.scopeQueries().last().contains(QStringLiteral("width=360")));
}

void OutputsPageTest::osciloscopioDesligadoNaoPede() {
  Rig rig;
  QTRY_VERIFY_WITH_TIMEOUT(rig.client.connected(), 3000);
  rig.combo("scopeMode")->setCurrentIndex(3);                 // "Desligado"
  const int before = rig.fake.scopeQueries().size();
  rig.page.refreshScope(); QTest::qWait(300);
  QCOMPARE(rig.fake.scopeQueries().size(), before);
  QCOMPARE(rig.label("scopeView")->text(), QStringLiteral("Desligado."));
  QVERIFY(rig.label("scopeView")->pixmap(Qt::ReturnByValue).isNull());
}

QTEST_MAIN(OutputsPageTest)
#include "outputs_page_test.moc"
