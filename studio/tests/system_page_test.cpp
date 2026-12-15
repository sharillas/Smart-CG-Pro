#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QtTest>

#include "fake_engine.h"
#include "system_page.h"

namespace {

QJsonObject json(const char* text) { return QJsonDocument::fromJson(text).object(); }

struct Rig {
  FakeEngine fake;
  EngineClient client{fake.port()};
  QTemporaryDir dir;
  SystemPage page{&client, dir.path()};

  QLabel* label(const char* name) { return page.findChild<QLabel*>(QString::fromLatin1(name)); }
};

const char* const kOff = R"j({"osc":{"enabled":false,"port":5702,"bind":"127.0.0.1","listening":false,"error":"","received":0,"rejected":0,"ignored":0},
  "rosstalk":{"enabled":false,"port":7788,"bind":"127.0.0.1","listening":false,"error":"","received":0,"rejected":0,"ignored":0,"connections":0},
  "tally":{"enabled":false,"port":4003,"bind":"127.0.0.1","listening":false,"error":"","received":0,"rejected":0,"ignored":0},
  "bindings":0,"problems":[],"events":[]})j";

}  // namespace

class SystemPageTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void semLigacoesTudoApareceDesligadoESemAvisos();
  void umLeitorAbertoDizOndeEscutaEQuantoJaRecebeu();
  void umaPortaOcupadaDizPorqueNaoAbriu();
  void oUltimoDisparoDizSeFoiCumpridoOuPorqueFalhou();
  void osAvisosDosFicheirosAparecemEDesapareceQuandoSaoCorrigidos();
  void asFontesDizemQuantasSaoEQualFalha();
  void osBotoesPedemAoMotorQueRelejaOsFicheiros();
  void oMosDizSeEstaLigadoOndeEscutaEOQueFezPorUltimo();
};

void SystemPageTest::semLigacoesTudoApareceDesligadoESemAvisos() {
  Rig rig;
  rig.page.showLinks(json(kOff));
  QCOMPARE(rig.label("linkOsc")->text(), QStringLiteral("desligado"));
  QCOMPARE(rig.label("linkRosstalk")->text(), QStringLiteral("desligado"));
  QCOMPARE(rig.label("linkTally")->text(), QStringLiteral("desligado"));
  QCOMPARE(rig.label("linkLast")->text(), QStringLiteral("nenhum ainda"));
  QVERIFY(rig.label("linkProblems")->isHidden());
  rig.page.showData(json(R"({"sources":[],"problems":[]})"));
  QCOMPARE(rig.label("linkData")->text(), QStringLiteral("nenhuma fonte configurada"));
}

void SystemPageTest::umLeitorAbertoDizOndeEscutaEQuantoJaRecebeu() {
  Rig rig;
  rig.page.showLinks(json(R"j({"osc":{"enabled":true,"port":5702,"bind":"127.0.0.1","listening":true,"error":"","received":12,"rejected":3,"ignored":1},
    "rosstalk":{"enabled":true,"port":7788,"bind":"0.0.0.0","listening":true,"error":"","received":4,"rejected":0,"ignored":0,"connections":2},
    "tally":{"enabled":false},"problems":[],"events":[]})j"));
  const QString osc = rig.label("linkOsc")->text();
  QVERIFY2(osc.contains(QStringLiteral("127.0.0.1:5702")) && osc.contains(QStringLiteral("12 recebidos")) && osc.contains(QStringLiteral("3 recusados")), qPrintable(osc));
  const QString ross = rig.label("linkRosstalk")->text();
  QVERIFY2(ross.contains(QStringLiteral("0.0.0.0:7788")) && ross.contains(QStringLiteral("2 ligações")), qPrintable(ross));
  QVERIFY(!rig.label("linkRosstalk")->text().contains(QStringLiteral("recusados")));
}

void SystemPageTest::umaPortaOcupadaDizPorqueNaoAbriu() {
  Rig rig;
  rig.page.showLinks(json(R"j({"osc":{"enabled":true,"port":5702,"bind":"127.0.0.1","listening":false,"error":"Address already in use"},"rosstalk":{},"tally":{},"problems":[],"events":[]})j"));
  const QString text = rig.label("linkOsc")->text();
  QVERIFY2(text.contains(QStringLiteral("5702")) && text.contains(QStringLiteral("não abriu")) && text.contains(QStringLiteral("Address already in use")), qPrintable(text));
}

void SystemPageTest::oUltimoDisparoDizSeFoiCumpridoOuPorqueFalhou() {
  Rig rig;
  rig.page.showLinks(json(R"j({"osc":{},"rosstalk":{},"tally":{},"problems":[],"events":[
    {"time":"2026-12-07T18:00:00","via":"osc","what":"/smartcg/take","result":"ok"}]})j"));
  QCOMPARE(rig.label("linkLast")->text(), QStringLiteral("OSC /smartcg/take: cumprido"));
  rig.page.showLinks(json(R"j({"osc":{},"rosstalk":{},"tally":{},"problems":[],"events":[
    {"time":"2026-12-07T18:00:01","via":"rosstalk","what":"GPI 1","result":"não há nada na antevisão"},
    {"time":"2026-12-07T18:00:00","via":"osc","what":"/smartcg/take","result":"ok"}]})j"));
  QCOMPARE(rig.label("linkLast")->text(), QStringLiteral("ROSSTALK GPI 1: falhou (não há nada na antevisão)"));
}

void SystemPageTest::osAvisosDosFicheirosAparecemEDesapareceQuandoSaoCorrigidos() {
  Rig rig;
  rig.page.showLinks(json(R"j({"osc":{},"rosstalk":{},"tally":{},"problems":["ligacoes.json: ligação 3: não percebi o disparo"],"events":[]})j"));
  rig.page.showData(json(R"j({"sources":[],"problems":["fontes.json: fonte \"Mau\": o id só pode ter letras minúsculas"]})j"));
  QVERIFY(!rig.label("linkProblems")->isHidden());
  QVERIFY(rig.label("linkProblems")->text().contains(QStringLiteral("ligação 3")));
  QVERIFY(rig.label("linkProblems")->text().contains(QStringLiteral("fonte \"Mau\"")));
  rig.page.showLinks(json(kOff));
  QVERIFY(!rig.label("linkProblems")->text().contains(QStringLiteral("ligação 3")));   // o que se corrigiu sai; o que resta fica
  QVERIFY(!rig.label("linkProblems")->isHidden());
  rig.page.showData(json(R"({"sources":[],"problems":[]})"));
  QVERIFY(rig.label("linkProblems")->isHidden());
}

void SystemPageTest::asFontesDizemQuantasSaoEQualFalha() {
  Rig rig;
  rig.page.showData(json(R"j({"sources":[{"id":"placar","state":"ok","error":""},{"id":"meteo","state":"loading","error":""}],"problems":[]})j"));
  QCOMPARE(rig.label("linkData")->text(), QStringLiteral("2 fontes, todas a ler bem"));
  rig.page.showData(json(R"j({"sources":[{"id":"placar","state":"ok","error":""},{"id":"meteo","state":"error","error":"o servidor respondeu 500"}],"problems":[]})j"));
  const QString text = rig.label("linkData")->text();
  QVERIFY2(text.contains(QStringLiteral("1 com erro")) && text.contains(QStringLiteral("meteo: o servidor respondeu 500")), qPrintable(text));
}

void SystemPageTest::osBotoesPedemAoMotorQueRelejaOsFicheiros() {
  Rig rig;
  rig.page.findChild<QPushButton*>(QStringLiteral("reloadLinks"))->click();
  QTRY_COMPARE(rig.fake.lastPath(), QStringLiteral("/api/links"));
  QCOMPARE(rig.fake.lastPostBody()[QStringLiteral("command")].toString(), QStringLiteral("reload"));
  rig.page.findChild<QPushButton*>(QStringLiteral("reloadData"))->click();
  QTRY_COMPARE(rig.fake.lastPath(), QStringLiteral("/api/data"));
  QCOMPARE(rig.fake.lastPostBody()[QStringLiteral("command")].toString(), QStringLiteral("reload"));
  rig.page.findChild<QPushButton*>(QStringLiteral("reloadMos"))->click();
  QTRY_COMPARE(rig.fake.lastPath(), QStringLiteral("/api/mos"));
  QCOMPARE(rig.fake.lastPostBody()[QStringLiteral("command")].toString(), QStringLiteral("reload"));
}

void SystemPageTest::oMosDizSeEstaLigadoOndeEscutaEOQueFezPorUltimo() {
  Rig rig;
  rig.page.showMos(json(R"j({"enabled":false,"upper":{"port":10541,"listening":false,"error":""},"lower":{"port":10540,"listening":false,"error":""},
    "connections":0,"received":0,"rejected":0,"problems":[],"alignments":[],"events":[]})j"));
  QCOMPARE(rig.label("linkMos")->text(), QStringLiteral("desligado"));
  QCOMPARE(rig.label("linkMosLast")->text(), QStringLiteral("nenhuma ainda"));

  rig.page.showMos(json(R"j({"enabled":true,"bind":"127.0.0.1","upper":{"port":10541,"listening":true,"error":""},"lower":{"port":10540,"listening":true,"error":""},
    "connections":1,"received":9,"rejected":2,"problems":[],"alignments":[{"roID":"R1"}],
    "events":[{"time":"t","what":"roStoryAppend R1","result":"ok"}]})j"));
  const QString text = rig.label("linkMos")->text();
  QVERIFY2(text.contains(QStringLiteral("127.0.0.1:10541")) && text.contains(QStringLiteral("10540")) && text.contains(QStringLiteral("1 ligações")) &&
               text.contains(QStringLiteral("9 mensagens")) && text.contains(QStringLiteral("2 recusadas")) && text.contains(QStringLiteral("1 alinhamentos")),
           qPrintable(text));
  QCOMPARE(rig.label("linkMosLast")->text(), QStringLiteral("roStoryAppend R1: cumprida"));

  rig.page.showMos(json(R"j({"enabled":true,"bind":"127.0.0.1","upper":{"port":10541,"listening":true},"lower":{"port":10540,"listening":false,"error":"em uso"},
    "problems":["mos.json: porta 99999 não serve"],"alignments":[],
    "events":[{"time":"t","what":"roCreate X","result":"o ncsID \"x\" não está autorizado"}]})j"));
  QVERIFY2(rig.label("linkMos")->text().contains(QStringLiteral("10540 dos objetos não abriu: em uso")), qPrintable(rig.label("linkMos")->text()));
  QVERIFY(rig.label("linkMosLast")->text().contains(QStringLiteral("recusada")));
  QVERIFY(!rig.label("linkProblems")->isHidden());
  QVERIFY(rig.label("linkProblems")->text().contains(QStringLiteral("porta 99999")));

  rig.page.showMos(json(R"j({"enabled":true,"upper":{"port":10541,"listening":false,"error":"Address already in use"},"lower":{},"problems":[],"alignments":[],"events":[]})j"));
  QVERIFY(rig.label("linkMos")->text().contains(QStringLiteral("a porta 10541 não abriu: Address already in use")));
  QVERIFY(rig.label("linkProblems")->isHidden());
}

QTEST_MAIN(SystemPageTest)
#include "system_page_test.moc"
