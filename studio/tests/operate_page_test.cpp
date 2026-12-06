#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QtTest>

#include <smartcg/core/monitor_frame.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "fake_engine.h"
#include "monitor_view.h"
#include "operate_page.h"
#include "projects_dialog.h"
#include "rundown_model.h"

namespace {

const char* kScenes = R"j({"scenes":[
  {"id":"oraculo","name":"Oráculo","defaultLayer":10,"fields":[{"id":"f0","title":"Nome","type":"text","default":"Nome"},{"id":"f1","title":"Cargo","type":"text","default":"Cargo"}]},
  {"id":"marcador","name":"Marcador","defaultLayer":12,"fields":[{"id":"f0","title":"Resultado","type":"text","default":"0"}]}]})j";

QJsonObject item(const QString& id, const QString& scene, const QString& first, int layer, const QString& key = QString(), const QString& status = QString(),
                 bool dirty = false, const QString& problem = QString()) {
  QJsonObject fields{{"f0", first}};
  if (scene == QLatin1String("oraculo")) fields.insert(QStringLiteral("f1"), QStringLiteral("Cargo"));
  return {{"id", id},       {"scene", scene}, {"sceneName", scene == QLatin1String("oraculo") ? QStringLiteral("Oráculo") : QStringLiteral("Marcador")},
          {"title", first}, {"name", ""},     {"layer", layer},
          {"fields", fields}, {"key", key},   {"duration", 0},
          {"status", status}, {"dirty", dirty}, {"problem", problem}};
}

// O alinhamento dos testes: três itens (Ana António, Bruno, o marcador com a tecla F5).
QJsonArray threeItems() {
  return {item(QStringLiteral("i1"), QStringLiteral("oraculo"), QStringLiteral("Ana António"), 10), item(QStringLiteral("i2"), QStringLiteral("oraculo"), QStringLiteral("Bruno"), 10),
          item(QStringLiteral("i3"), QStringLiteral("marcador"), QStringLiteral("2 – 1"), 12, QStringLiteral("F5"))};
}

QByteArray rundownEvent(const QJsonArray& items, const QString& cursor, const QString& lastTaken = QString(), const QJsonArray& onAir = {}, bool canUndo = false,
                        const QString& previewError = QString()) {
  const QJsonObject event{{"event", "rundown"},
                          {"project", QJsonObject{{"id", "evento"}, {"name", "Evento"}}},
                          {"rundown", QJsonObject{{"id", "sabado"}, {"name", "Sábado"}}},
                          {"items", items},
                          {"cursor", cursor},
                          {"lastTaken", lastTaken},
                          {"canUndo", canUndo},
                          {"onAir", onAir},
                          {"previewError", previewError}};
  return QJsonDocument(event).toJson(QJsonDocument::Compact);
}

QByteArray stateEvent(const QJsonArray& layers = {}) {
  const QJsonObject event{{"event", "state"},
                          {"resolution", QJsonObject{{"width", 1920}, {"height", 1080}}},
                          {"maxLayers", 20},
                          {"layers", layers},
                          {"outputs", QJsonArray{QJsonObject{{"name", "Ecrã 2"}, {"status", "ok"}}}},
                          {"outputProblems", QJsonArray{}},
                          {"monitors", QJsonObject{{"name", ""}, {"width", 0}, {"height", 0}}}};
  return QJsonDocument(event).toJson(QJsonDocument::Compact);
}

// A página Operar ligada a um motor a fingir, com o alinhamento de três itens e a antevisão no primeiro.
struct Rig {
  QTemporaryDir dir;
  FakeEngine fake;
  EngineClient client;
  OperatePage page;
  const QString kRundown = QStringLiteral("/api/rundown");

  explicit Rig(bool withRundown = true) : client(fake.port()), page(&client, dir.path()) {
    fake.setScenes(kScenes);
    QSignalSpy scenes(&client, &EngineClient::scenesReceived);
    page.resize(1200, 760);
    page.show();
    page.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&page));
    QTRY_VERIFY(client.connected());
    QTRY_VERIFY(scenes.count() >= 1);   // a página pede as cenas ao ligar-se: os títulos dos campos vêm daí
    fake.pushEvent(stateEvent());
    if (withRundown) {
      show(rundownEvent(threeItems(), QStringLiteral("i1")));
      QTRY_COMPARE(list()->model()->rowCount(), 3);
      QTRY_VERIFY(field("f0") != nullptr);
    }
    QTRY_VERIFY(client.pendingCommands() == 0);
    fake.clearPosts();
  }
  void show(const QByteArray& event) {
    fake.pushEvent(event);
    const QJsonObject wanted = QJsonDocument::fromJson(event).object();
    QTRY_COMPARE(client.rundown().value(QStringLiteral("cursor")), wanted.value(QStringLiteral("cursor")));
    QTRY_COMPARE(client.rundown().value(QStringLiteral("items")), wanted.value(QStringLiteral("items")));
    QTRY_COMPARE(client.rundown().value(QStringLiteral("onAir")), wanted.value(QStringLiteral("onAir")));
    QCoreApplication::processEvents();
  }
  QListView* list() { return page.findChild<QListView*>(QStringLiteral("rundownList")); }
  QLineEdit* field(const char* id) { return page.findChild<QLineEdit*>(QStringLiteral("field_") + QString::fromLatin1(id)); }
  QLineEdit* search() { return page.findChild<QLineEdit*>(QStringLiteral("search")); }
  QPushButton* button(const char* name) { return page.findChild<QPushButton*>(QString::fromLatin1(name)); }
  MonitorView* monitor(const char* name) { return page.findChild<MonitorView*>(QString::fromLatin1(name)); }
  QList<QJsonObject> posts() const { return fake.posts(kRundown); }
  QStringList commands() const {
    QStringList names;
    for (const QJsonObject& body : posts()) names.append(body.value(QStringLiteral("command")).toString());
    return names;
  }
  // Espera que os pedidos feitos até agora tenham chegado ao motor.
  void settle() {
    QTRY_VERIFY(client.pendingCommands() == 0);
    QTest::qWait(30);
  }
  void focus(QWidget* widget) {
    widget->setFocus();
    QTRY_VERIFY(widget->hasFocus());
  }
};

}  // namespace

// ------------------------------------------------------------------------------------------- monitores

class MonitorViewTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void asMargensSaoAsDaEbuR95() {
    const QRectF picture(0, 0, 1000, 500);
    QCOMPARE(MonitorView::actionSafe(picture), QRectF(35, 17.5, 930, 465));
    QCOMPARE(MonitorView::graphicsSafe(picture), QRectF(50, 25, 900, 450));
  }

  void xadrezOuPretoEMargensPorCima() {
    MonitorView view;
    view.resize(800, 450);
    view.setChecker(false);
    QCOMPARE(view.grab().toImage().pixelColor(400, 225), QColor(Qt::black));
    view.setChecker(true);
    QVERIFY(view.grab().toImage().pixelColor(400, 225) != QColor(Qt::black));
    // A linha da margem de grafismo fica a 5 % do lado esquerdo; sem margens não há lá nada de ciano.
    const QPoint onLine(view.pictureRect().left() + 40, 225);
    view.setChecker(false);
    QCOMPARE(view.grab().toImage().pixelColor(onLine), QColor(Qt::black));
    view.setMargins(true);
    const QColor line = view.grab().toImage().pixelColor(onLine);
    QVERIFY2(line.blue() > 150 && line.blue() > line.red(), qPrintable(line.name()));
  }

  void aImagemOcupaOQuadroSemDeformar() {
    MonitorView view;
    view.resize(800, 600);  // mais alto do que 16:9: sobram barras em cima e em baixo
    QCOMPARE(view.pictureRect(), QRect(0, 75, 800, 450));
    QImage red(160, 90, QImage::Format_ARGB32_Premultiplied);
    red.fill(Qt::red);
    view.setImage(red);
    const QImage shot = view.grab().toImage();
    QCOMPARE(shot.pixelColor(400, 300), QColor(Qt::red));
    QVERIFY(shot.pixelColor(400, 20) != QColor(Qt::red));
    view.setMessage(QStringLiteral("À espera do motor"));
    QCOMPARE(view.message(), QStringLiteral("À espera do motor"));
  }

  void aFonteLeAZonaDoMotorEDesisteDeUmaQueNaoExiste() {
    // Uma zona como a do motor, criada aqui.
    const std::size_t bytes = smartcg::monitorBytes(64, 36, 2);
    const QString name = QStringLiteral("Local\\SmartCGPro.teste.%1").arg(QCoreApplication::applicationPid());
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, static_cast<DWORD>(bytes), reinterpret_cast<const wchar_t*>(name.utf16()));
    QVERIFY(mapping != nullptr);
    void* base = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes);
    QVERIFY(base != nullptr);
    smartcg::initMonitor(base, 64, 36, 2);

    MonitorSource source;
    source.open(name);
    QVERIFY(source.isOpen());
    QImage image;
    QVERIFY(!source.read(0, image));  // ainda nada foi escrito
    std::uint8_t* pixels = smartcg::beginWrite(base, 1);
    for (int i = 0; i < 64 * 36; i++) {  // BGRA: azul opaco
      pixels[i * 4 + 0] = 255; pixels[i * 4 + 1] = 0; pixels[i * 4 + 2] = 0; pixels[i * 4 + 3] = 255;
    }
    smartcg::endWrite(base, 1);
    QVERIFY(source.read(1, image));
    QCOMPARE(image.size(), QSize(64, 36));
    QCOMPARE(image.pixelColor(10, 10), QColor(0, 0, 255));
    QVERIFY(!source.read(1, image));  // a mesma imagem não se lê duas vezes
    QVERIFY(!source.read(0, image));

    source.open(QStringLiteral("Local\\SmartCGPro.nao.existe"));
    QVERIFY(!source.isOpen());
    QVERIFY(!source.read(1, image));
    source.open(name);
    QVERIFY(source.read(1, image));   // reabrir começa do princípio
    source.open(QString());
    QVERIFY(!source.isOpen());
    UnmapViewOfFile(base);
    CloseHandle(mapping);
  }
};

// ----------------------------------------------------------------------------------------- alinhamento

class RundownModelTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void osDadosVemDoAlinhamento() {
    RundownModel model;
    QJsonArray items = threeItems();
    items[0] = item(QStringLiteral("i1"), QStringLiteral("oraculo"), QStringLiteral("Ana António"), 10, QString(), QStringLiteral("onair"), true);
    model.setRundown(QJsonDocument::fromJson(rundownEvent(items, QStringLiteral("i2"))).object());
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.index(0).data(RundownModel::StatusRole).toString(), QStringLiteral("onair"));
    QVERIFY(model.index(0).data(RundownModel::DirtyRole).toBool());
    QVERIFY(model.index(1).data(RundownModel::CursorRole).toBool());
    QVERIFY(!model.index(0).data(RundownModel::CursorRole).toBool());
    QCOMPARE(model.index(2).data(RundownModel::KeyRole).toString(), QStringLiteral("F5"));
    QCOMPARE(model.index(2).data(RundownModel::NumberRole).toInt(), 3);
    QCOMPARE(model.rowOf(QStringLiteral("i3")), 2);
    QCOMPARE(model.rowOf(QStringLiteral("i9")), -1);
  }

  void comOsMesmosItensALinhaEscolhidaNaoSePerde() {
    RundownModel model;
    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
    model.setRundown(QJsonDocument::fromJson(rundownEvent(threeItems(), QStringLiteral("i1"))).object());
    QCOMPARE(resets.count(), 1);
    QJsonArray changed = threeItems();
    changed[1] = item(QStringLiteral("i2"), QStringLiteral("oraculo"), QStringLiteral("Bruno Dias"), 10);
    model.setRundown(QJsonDocument::fromJson(rundownEvent(changed, QStringLiteral("i2"))).object());
    QCOMPARE(resets.count(), 1);  // só os dados mudaram
    QCOMPARE(model.index(1).data(RundownModel::TitleRole).toString(), QStringLiteral("Bruno Dias"));
    changed.removeAt(0);
    model.setRundown(QJsonDocument::fromJson(rundownEvent(changed, QStringLiteral("i2"))).object());
    QCOMPARE(resets.count(), 2);
  }

  void aPesquisaNaoOlhaAMaiusculasNemAAcentos() {
    RundownModel model;
    model.setRundown(QJsonDocument::fromJson(rundownEvent(threeItems(), QStringLiteral("i1"))).object());
    RundownFilter filter;
    filter.setSourceModel(&model);
    filter.setQuery(QStringLiteral("  ANTONIO "));
    QCOMPARE(filter.rowCount(), 1);
    QCOMPARE(filter.index(0, 0).data(RundownModel::IdRole).toString(), QStringLiteral("i1"));
    QCOMPARE(filter.index(0, 0).data(RundownModel::NumberRole).toInt(), 1);
    filter.setQuery(QStringLiteral("marcador"));  // pela cena
    QCOMPARE(filter.rowCount(), 1);
    filter.setQuery(QStringLiteral("cargo"));     // por um campo que não é o título
    QCOMPARE(filter.rowCount(), 2);
    filter.setQuery(QStringLiteral("zzz"));
    QCOMPARE(filter.rowCount(), 0);
    filter.setQuery(QString());
    QCOMPARE(filter.rowCount(), 3);
  }

  void largarUmItemPedeAPosicaoCerta() {
    RundownModel model;
    model.setRundown(QJsonDocument::fromJson(rundownEvent(threeItems(), QStringLiteral("i1"))).object());
    QSignalSpy moves(&model, &RundownModel::moveRequested);
    std::unique_ptr<QMimeData> first(model.mimeData({model.index(0)}));
    // Largar o primeiro depois do último: fica na posição 2. A lista não muda sozinha.
    QVERIFY(!model.dropMimeData(first.get(), Qt::MoveAction, 3, 0, QModelIndex()));
    QCOMPARE(moves.count(), 1);
    QCOMPARE(moves[0][0].toString(), QStringLiteral("i1")); QCOMPARE(moves[0][1].toInt(), 2);
    QCOMPARE(model.idAt(0), QStringLiteral("i1"));
    std::unique_ptr<QMimeData> last(model.mimeData({model.index(2)}));
    model.dropMimeData(last.get(), Qt::MoveAction, 0, 0, QModelIndex());   // o último para o princípio
    QCOMPARE(moves[1][0].toString(), QStringLiteral("i3")); QCOMPARE(moves[1][1].toInt(), 0);
    model.dropMimeData(last.get(), Qt::MoveAction, 2, 0, QModelIndex());   // largado onde já estava: nada
    model.dropMimeData(last.get(), Qt::MoveAction, 3, 0, QModelIndex());
    QCOMPARE(moves.count(), 2);
    QMimeData other;
    QVERIFY(!model.dropMimeData(&other, Qt::MoveAction, 0, 0, QModelIndex()));
    QCOMPARE(moves.count(), 2);
  }
};

// --------------------------------------------------------------------------------------- página Operar

class OperatePageTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void mostraOAlinhamentoEOItemDaAntevisao() {
    Rig rig;
    QCOMPARE(rig.list()->currentIndex().row(), 0);
    QCOMPARE(rig.button("projectButton")->text(), QStringLiteral("Evento › Sábado"));
    QCOMPARE(rig.field("f0")->text(), QStringLiteral("Ana António"));
    QCOMPARE(rig.field("f1")->text(), QStringLiteral("Cargo"));
    QVERIFY(rig.button("takeButton")->isEnabled());
    QVERIFY(!rig.button("outButton")->isEnabled());
    QVERIFY(rig.page.findChild<QLabel*>(QStringLiteral("infoLabel"))->text().contains(QStringLiteral("1920 × 1080")));
    // Nenhum botão da página fica com o foco do teclado.
    for (QPushButton* b : rig.page.findChildren<QPushButton*>()) QVERIFY2(b->focusPolicy() == Qt::NoFocus, qPrintable(b->objectName()));
  }

  void aSelecaoSegueOMotor() {
    Rig rig;
    rig.show(rundownEvent(threeItems(), QStringLiteral("i3")));
    QTRY_COMPARE(rig.list()->currentIndex().row(), 2);
    QTRY_COMPARE(rig.field("f0")->text(), QStringLiteral("2 – 1"));
    QVERIFY(rig.field("f1") == nullptr);   // o marcador só tem um campo
    QVERIFY(rig.commands().isEmpty());       // acertar a seleção não é um pedido do operador
    rig.show(rundownEvent(threeItems(), QString()));
    QTRY_VERIFY(!rig.list()->currentIndex().isValid());
    QVERIFY(!rig.button("takeButton")->isEnabled());
    QCOMPARE(rig.monitor("previewMonitor")->message(), QStringLiteral("Fim do alinhamento"));
  }

  void espacoPoeNoArOItemDaAntevisao() {
    Rig rig;
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_Space);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("take")});
    QVERIFY(!rig.posts().first().contains(QStringLiteral("item")));
  }

  void espacoNumCampoEscreveUmEspacoENaoPoeNoAr() {
    Rig rig;
    QLineEdit* name = rig.field("f0");
    rig.focus(name);
    name->selectAll();
    QTest::keyClicks(name, QStringLiteral("Rui"));
    QTest::keyClick(name, Qt::Key_Space);
    QTest::keyClick(name, Qt::Key_Space, Qt::ShiftModifier);
    QTest::keyClicks(name, QStringLiteral("Sa"));
    QCOMPARE(name->text(), QStringLiteral("Rui  Sa"));
    rig.settle();
    QTest::qWait(300);
    for (const QString& command : rig.commands()) QVERIFY2(command == QLatin1String("edit"), qPrintable(command));
    QVERIFY(rig.fake.posts(QStringLiteral("/api/clear")).isEmpty());
  }

  void escNumCampoSoSaiDoCampo() {
    Rig rig;
    QLineEdit* name = rig.field("f0");
    rig.focus(name);
    QTest::keyClick(name, Qt::Key_Escape);
    QTRY_VERIFY(rig.list()->hasFocus());
    QTest::qWait(100);
    QVERIFY(rig.fake.posts(QStringLiteral("/api/clear")).isEmpty());
    // Fora de um campo, Esc limpa tudo.
    QTest::keyClick(rig.list(), Qt::Key_Escape);
    QTRY_COMPARE(rig.fake.posts(QStringLiteral("/api/clear")).size(), 1);
  }

  void escNaPesquisaLimpaAPesquisaENaoOAr() {
    Rig rig;
    rig.focus(rig.search());
    QTest::keyClicks(rig.search(), QStringLiteral("bruno"));
    QTRY_COMPARE(rig.list()->model()->rowCount(), 1);
    QTest::keyClick(rig.search(), Qt::Key_Escape);
    QTRY_COMPARE(rig.list()->model()->rowCount(), 3);
    QVERIFY(rig.search()->text().isEmpty());
    QTest::qWait(100);
    QVERIFY(rig.fake.posts(QStringLiteral("/api/clear")).isEmpty());
  }

  void shiftEspacoTiraOUltimoQueEntrou() {
    Rig rig;
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_Space, Qt::ShiftModifier);   // nada entrou ainda
    QTest::qWait(100);
    QVERIFY(rig.commands().isEmpty());
    QJsonArray items = threeItems();
    items[0] = item(QStringLiteral("i1"), QStringLiteral("oraculo"), QStringLiteral("Ana António"), 10, QString(), QStringLiteral("onair"));
    rig.show(rundownEvent(items, QStringLiteral("i2"), QStringLiteral("i1"), {QJsonObject{{"layer", 10}, {"item", "i1"}, {"state", "onair"}, {"remainingMs", QJsonValue()}}}));
    QTRY_VERIFY(rig.button("outButton")->isEnabled());
    QTest::keyClick(rig.list(), Qt::Key_Space, Qt::ShiftModifier);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("out")});
    QVERIFY(!rig.posts().first().contains(QStringLiteral("item")));
    // O último que entrou já saiu (só está no ar outro): o botão desliga-se.
    rig.show(rundownEvent(threeItems(), QStringLiteral("i2"), QStringLiteral("i1"), {QJsonObject{{"layer", 12}, {"item", "i3"}, {"state", "onair"}, {"remainingMs", QJsonValue()}}}));
    QTRY_VERIFY(!rig.button("outButton")->isEnabled());
  }

  void aTeclaDeUmItemAlternaOMesmoDentroDeUmCampo() {
    Rig rig;
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_F5);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("toggle")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("item")).toString(), QStringLiteral("i3"));
    rig.focus(rig.field("f0"));
    QTest::keyClick(rig.field("f0"), Qt::Key_F5);
    QTRY_COMPARE(rig.commands().count(QStringLiteral("toggle")), 2);
    QTest::keyClick(rig.field("f0"), Qt::Key_F6);   // nenhum item tem a F6
    rig.settle();
    QCOMPARE(rig.commands().count(QStringLiteral("toggle")), 2);
  }

  void escreverNumCampoEnviaOTextoPassadoUmInstante() {
    Rig rig;
    QLineEdit* name = rig.field("f0");
    rig.focus(name);
    name->selectAll();
    QTest::keyClicks(name, QStringLiteral("Rita"));
    QVERIFY(rig.commands().isEmpty());   // não é um pedido por tecla
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("edit")});
    const QJsonObject body = rig.posts().first();
    QCOMPARE(body.value(QStringLiteral("item")).toString(), QStringLiteral("i1"));
    QCOMPARE(body.value(QStringLiteral("fields")).toObject().value(QStringLiteral("f0")).toString(), QStringLiteral("Rita"));
    QVERIFY(!body.value(QStringLiteral("fields")).toObject().contains(QStringLiteral("f1")));   // só o que mudou
  }

  void escreverECarregarLogoEmEspacoEnviaPrimeiroOTexto() {
    Rig rig;
    QLineEdit* name = rig.field("f0");
    rig.focus(name);
    name->selectAll();
    QTest::keyClicks(name, QStringLiteral("Rita"));
    QTest::keyClick(name, Qt::Key_Escape);         // volta ao alinhamento
    QTRY_VERIFY(rig.list()->hasFocus());
    QTest::keyClick(rig.list(), Qt::Key_Space);
    QTRY_COMPARE(rig.commands(), (QStringList{QStringLiteral("edit"), QStringLiteral("take")}));
    QCOMPARE(rig.posts().first().value(QStringLiteral("fields")).toObject().value(QStringLiteral("f0")).toString(), QStringLiteral("Rita"));
  }

  void enterPassaAoCampoSeguinteEDepoisAoAlinhamento() {
    Rig rig;
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_Return);
    QTRY_VERIFY(rig.field("f0")->hasFocus());
    QTest::keyClick(rig.field("f0"), Qt::Key_Return);
    QTRY_VERIFY(rig.field("f1")->hasFocus());
    QTest::keyClick(rig.field("f1"), Qt::Key_Return);
    QTRY_VERIFY(rig.list()->hasFocus());
  }

  void oQueOMotorDizNaoApagaOQueSeEstaAEscrever() {
    Rig rig;
    QLineEdit* name = rig.field("f0");
    rig.focus(name);
    name->selectAll();
    QTest::keyClicks(name, QStringLiteral("Rita Lo"));
    QJsonArray items = threeItems();
    QJsonObject changed = item(QStringLiteral("i1"), QStringLiteral("oraculo"), QStringLiteral("Ana António"), 10);
    changed.insert(QStringLiteral("fields"), QJsonObject{{"f0", "Rita"}, {"f1", "Realizadora"}});
    items[0] = changed;
    rig.show(rundownEvent(items, QStringLiteral("i1")));
    QTRY_COMPARE(rig.field("f1")->text(), QStringLiteral("Realizadora"));
    QCOMPARE(name->text(), QStringLiteral("Rita Lo"));
    QVERIFY(name->hasFocus());
  }

  void aListaDeCenasChegarNaoTiraOCursorAQuemEscreve() {
    Rig rig;
    QLineEdit* name = rig.field("f0");
    rig.focus(name);
    name->selectAll();
    QTest::keyClicks(name, QStringLiteral("Rita"));
    QSignalSpy scenes(&rig.client, &EngineClient::scenesReceived);
    rig.client.requestScenes();                    // é o que acontece ao abrir "Adicionar item"
    QTRY_COMPARE(scenes.count(), 1);
    QCoreApplication::processEvents();
    QCOMPARE(rig.field("f0"), name);               // o campo é o mesmo
    QVERIFY(name->hasFocus());
    QCOMPARE(name->text(), QStringLiteral("Rita"));
    // Se a cena ganhar um campo, o painel refaz-se com ele, sem perder o que se escreveu.
    QByteArray changed = kScenes;
    changed.replace(R"({"id":"f1","title":"Cargo","type":"text","default":"Cargo"})", R"({"id":"f1","title":"Cargo","type":"text","default":"Cargo"},{"id":"f2","title":"Empresa","type":"text","default":""})");
    rig.fake.setScenes(changed);
    rig.client.requestScenes();
    QTRY_VERIFY(rig.field("f2") != nullptr);
    QTRY_VERIFY(rig.commands().contains(QStringLiteral("edit")));
    QCOMPARE(rig.posts().first().value(QStringLiteral("fields")).toObject().value(QStringLiteral("f0")).toString(), QStringLiteral("Rita"));
  }

  void fecharAPaginaAMeioDeEscreverEnviaOTextoENaoRebenta() {
    QTemporaryDir dir;
    FakeEngine fake;
    fake.setScenes(kScenes);
    EngineClient client(fake.port());
    {
      OperatePage page(&client, dir.path());
      QSignalSpy scenes(&client, &EngineClient::scenesReceived);
      page.show();
      page.activateWindow();
      QVERIFY(QTest::qWaitForWindowActive(&page));
      QTRY_VERIFY(scenes.count() >= 1);
      fake.pushEvent(rundownEvent(threeItems(), QStringLiteral("i1")));
      QTRY_VERIFY(page.findChild<QLineEdit*>(QStringLiteral("field_f0")) != nullptr);
      auto* name = page.findChild<QLineEdit*>(QStringLiteral("field_f0"));
      name->setFocus();
      QTRY_VERIFY(name->hasFocus());
      name->selectAll();
      QTest::keyClicks(name, QStringLiteral("Rita"));
    }   // a página é destruída com o cursor no campo e o texto por enviar
    QTRY_COMPARE(fake.posts(QStringLiteral("/api/rundown")).size(), 1);
    QCOMPARE(fake.posts(QStringLiteral("/api/rundown")).first().value(QStringLiteral("fields")).toObject().value(QStringLiteral("f0")).toString(), QStringLiteral("Rita"));
  }

  void aPesquisaFiltraEEnterEscolheOPrimeiro() {
    Rig rig;
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_F, Qt::ControlModifier);
    QTRY_VERIFY(rig.search()->hasFocus());
    QTest::keyClicks(rig.search(), QStringLiteral("bru"));
    QTRY_COMPARE(rig.list()->model()->rowCount(), 1);
    QTest::keyClick(rig.search(), Qt::Key_Return);
    QTRY_VERIFY(rig.list()->hasFocus());
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("cursor")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("item")).toString(), QStringLiteral("i2"));
    // Pôr no ar limpa a pesquisa, para se ver onde ficou a antevisão.
    rig.show(rundownEvent(threeItems(), QStringLiteral("i2")));
    QTest::keyClick(rig.list(), Qt::Key_Space);
    QTRY_VERIFY(rig.commands().contains(QStringLiteral("take")));
    QVERIFY(rig.search()->text().isEmpty());
    QCOMPARE(rig.list()->model()->rowCount(), 3);
    // Sem resultados, a lista diz porquê.
    rig.search()->setText(QStringLiteral("zzz"));
    QTRY_VERIFY(rig.page.findChild<QLabel*>(QStringLiteral("listHint"))->text().contains(QStringLiteral("pesquisa")));
  }

  void asSetasMudamOItemDaAntevisao() {
    Rig rig;
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_Down);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("cursor")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("item")).toString(), QStringLiteral("i2"));
    // Escrever letras na lista não salta para o item que comece por elas.
    QTest::keyClick(rig.list(), Qt::Key_A);
    rig.settle();
    QCOMPARE(rig.commands().size(), 1);
  }

  void deleteRemoveECtrlZRepoeMasNumCampoSaoDoTexto() {
    Rig rig;
    QLineEdit* name = rig.field("f0");
    rig.focus(name);
    name->setCursorPosition(0);
    QTest::keyClick(name, Qt::Key_Delete);
    QCOMPARE(name->text(), QStringLiteral("na António"));
    QTest::keyClick(name, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(name->text(), QStringLiteral("Ana António"));
    QTest::keyClick(name, Qt::Key_Escape);
    QTRY_VERIFY(rig.list()->hasFocus());
    rig.settle();
    QVERIFY(!rig.commands().contains(QStringLiteral("remove")));
    QVERIFY(!rig.commands().contains(QStringLiteral("restore-removed")));

    rig.fake.clearPosts();
    QTest::keyClick(rig.list(), Qt::Key_Z, Qt::ControlModifier);   // nada foi removido: nada a repor
    QTest::keyClick(rig.list(), Qt::Key_Delete);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("remove")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("item")).toString(), QStringLiteral("i1"));
    QJsonArray items = threeItems();
    items.removeAt(0);
    rig.show(rundownEvent(items, QStringLiteral("i2"), QString(), {}, /*canUndo=*/true));
    QTest::keyClick(rig.list(), Qt::Key_Z, Qt::ControlModifier);
    QTRY_COMPARE(rig.commands(), (QStringList{QStringLiteral("remove"), QStringLiteral("restore-removed")}));
  }

  void adicionarDuplicarEMover() {
    Rig rig;
    rig.focus(rig.list());
    rig.page.addItem(QStringLiteral("marcador"));
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("add")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("scene")).toString(), QStringLiteral("marcador"));
    QCOMPARE(rig.posts().first().value(QStringLiteral("after")).toString(), QStringLiteral("i1"));
    // O motor respondeu com o item i9: quando ele chega, o cursor vai para o primeiro campo.
    rig.settle();
    QJsonArray items = threeItems();
    items.insert(1, item(QStringLiteral("i9"), QStringLiteral("marcador"), QStringLiteral("0"), 12));
    rig.show(rundownEvent(items, QStringLiteral("i9")));
    QTRY_VERIFY(rig.field("f0") && rig.field("f0")->hasFocus());
    QCOMPARE(rig.field("f0")->text(), QStringLiteral("0"));
    QCOMPARE(rig.field("f0")->selectedText(), QStringLiteral("0"));   // pronto a escrever por cima

    rig.fake.clearPosts();
    QTest::keyClick(rig.field("f0"), Qt::Key_Escape);
    QTRY_VERIFY(rig.list()->hasFocus());
    QTest::keyClick(rig.list(), Qt::Key_D, Qt::ControlModifier);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("duplicate")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("item")).toString(), QStringLiteral("i9"));
    rig.settle();
    rig.fake.clearPosts();
    QTest::keyClick(rig.list(), Qt::Key_Down, Qt::AltModifier);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("move")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("to")).toInt(), 2);
    rig.settle();
    rig.fake.clearPosts();
    rig.show(rundownEvent(items, QStringLiteral("i1")));
    QTest::keyClick(rig.list(), Qt::Key_Up, Qt::AltModifier);       // já é o primeiro
    rig.settle();
    QVERIFY(rig.commands().isEmpty());
  }

  void osOutrosDadosDoItemSeguemLogo() {
    Rig rig;
    auto* key = rig.page.findChild<QComboBox*>(QStringLiteral("itemKey"));
    QCOMPARE(key->count(), 13);
    key->setCurrentIndex(key->findData(QStringLiteral("F7")));
    Q_EMIT key->activated(key->currentIndex());
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("edit")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("key")).toString(), QStringLiteral("F7"));
    rig.settle(); rig.fake.clearPosts();
    auto* layer = rig.page.findChild<QSpinBox*>(QStringLiteral("itemLayer"));
    QCOMPARE(layer->value(), 10);
    rig.focus(layer);
    layer->setValue(14);
    QTest::keyClick(layer, Qt::Key_Return);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("edit")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("layer")).toInt(), 14);
    rig.settle(); rig.fake.clearPosts();
    auto* duration = rig.page.findChild<QDoubleSpinBox*>(QStringLiteral("itemDuration"));
    QCOMPARE(duration->text(), QStringLiteral("até ser tirado"));
    rig.focus(duration);
    duration->setValue(4.5);
    QTest::keyClick(duration, Qt::Key_Return);
    QTRY_VERIFY(!rig.posts().isEmpty() && rig.posts().last().contains(QStringLiteral("duration")));
    QCOMPARE(rig.posts().last().value(QStringLiteral("duration")).toDouble(), 4.5);
  }

  void comOCursorNumaOpcaoDoItemAsTeclasNaoOperam() {
    Rig rig;
    auto* key = rig.page.findChild<QComboBox*>(QStringLiteral("itemKey"));
    rig.focus(key);
    QTest::keyClick(key, Qt::Key_Space);
    QTest::keyClick(key, Qt::Key_Space, Qt::ShiftModifier);
    QTest::keyClick(key, Qt::Key_Delete);
    auto* layer = rig.page.findChild<QSpinBox*>(QStringLiteral("itemLayer"));
    rig.focus(layer);
    QTest::keyClick(layer, Qt::Key_Space);
    QTest::keyClick(layer, Qt::Key_Delete);
    rig.settle();
    QTest::qWait(250);
    for (const QString& command : rig.commands()) QVERIFY2(command == QLatin1String("edit"), qPrintable(command));
    // Esc devolve o teclado ao alinhamento sem limpar o ar; daí o Espaço volta a operar.
    QTest::keyClick(layer, Qt::Key_Escape);
    QTRY_VERIFY(rig.list()->hasFocus());
    QVERIFY(rig.fake.posts(QStringLiteral("/api/clear")).isEmpty());
    QTest::keyClick(rig.list(), Qt::Key_Space);
    QTRY_VERIFY(rig.commands().contains(QStringLiteral("take")));
  }

  void umItemQueNaoPodeIrParaOArNaoVai() {
    Rig rig;
    QJsonArray items = threeItems();
    items[0] = item(QStringLiteral("i1"), QStringLiteral("oraculo"), QStringLiteral("Ana António"), 10, QString(), QString(), false, QStringLiteral("cena em falta"));
    rig.show(rundownEvent(items, QStringLiteral("i1")));
    QTRY_VERIFY(!rig.button("takeButton")->isEnabled());
    QVERIFY(rig.page.findChild<QLabel*>(QStringLiteral("itemHint"))->text().contains(QStringLiteral("cena em falta")));
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_Space);
    rig.settle();
    QVERIFY(rig.commands().isEmpty());
    // Uma antevisão que não se consegue fazer diz porquê no monitor.
    rig.show(rundownEvent(threeItems(), QStringLiteral("i1"), QString(), {}, false, QStringLiteral("falta a imagem logo.png")));
    QTRY_VERIFY(rig.monitor("previewMonitor")->message().contains(QStringLiteral("falta a imagem logo.png")));
  }

  void ctrlEnterAtualizaOQueEstaNoAr() {
    Rig rig;
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_Return, Qt::ControlModifier);   // o item não está no ar: nada
    rig.settle();
    QVERIFY(rig.commands().isEmpty());
    QVERIFY(!rig.button("updateButton")->isEnabled());
    QJsonArray items = threeItems();
    items[0] = item(QStringLiteral("i1"), QStringLiteral("oraculo"), QStringLiteral("Ana António"), 10, QString(), QStringLiteral("onair"), /*dirty=*/true);
    rig.show(rundownEvent(items, QStringLiteral("i1"), QStringLiteral("i1"), {QJsonObject{{"layer", 10}, {"item", "i1"}, {"state", "onair"}, {"remainingMs", QJsonValue()}}}));
    QTRY_VERIFY(rig.button("updateButton")->isEnabled());
    QTest::keyClick(rig.list(), Qt::Key_Return, Qt::ControlModifier);
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("update")});
    // A escrever num campo de um item que está no ar: Ctrl+Enter envia o texto e depois atualiza.
    rig.settle(); rig.fake.clearPosts();
    items[0] = item(QStringLiteral("i1"), QStringLiteral("oraculo"), QStringLiteral("Ana António"), 10, QString(), QStringLiteral("onair"), /*dirty=*/false);
    rig.show(rundownEvent(items, QStringLiteral("i1"), QStringLiteral("i1"), {QJsonObject{{"layer", 10}, {"item", "i1"}, {"state", "onair"}, {"remainingMs", QJsonValue()}}}));
    rig.focus(rig.field("f0"));
    QTest::keyClicks(rig.field("f0"), QStringLiteral("!"));
    QTest::keyClick(rig.field("f0"), Qt::Key_Return, Qt::ControlModifier);
    QTRY_COMPARE(rig.commands(), (QStringList{QStringLiteral("edit"), QStringLiteral("update")}));
  }

  void noArAgoraMostraAsCamadasEDeixaTirarCadaUma() {
    Rig rig;
    QJsonArray items = threeItems();
    items[0] = item(QStringLiteral("i1"), QStringLiteral("oraculo"), QStringLiteral("Ana António"), 10, QString(), QStringLiteral("onair"));
    rig.show(rundownEvent(items, QStringLiteral("i2"), QStringLiteral("i1"), {QJsonObject{{"layer", 10}, {"item", "i1"}, {"state", "onair"}, {"remainingMs", 4200}}}));
    rig.fake.pushEvent(stateEvent({QJsonObject{{"layer", 10}, {"scene", "oraculo"}, {"state", "hold"}, {"fields", QJsonObject{{"f0", "Ana António"}}}},
                                   QJsonObject{{"layer", 14}, {"scene", "marcador"}, {"state", "hold"}, {"fields", QJsonObject{{"f0", "Pela API"}}}}}));
    QTRY_VERIFY(rig.button("outLayer_10") != nullptr);
    QTRY_VERIFY(rig.button("outLayer_14") != nullptr);
    QCOMPARE(rig.page.findChild<QLabel*>(QStringLiteral("freeLayers"))->text(), QStringLiteral("18 camadas livres"));
    auto* countdown = rig.page.findChild<QLabel*>(QStringLiteral("countdown_10"));
    QVERIFY(countdown != nullptr);
    QVERIFY2(countdown->text().contains(QStringLiteral("sai em ")), qPrintable(countdown->text()));
    QVERIFY(rig.page.findChild<QLabel*>(QStringLiteral("countdown_14")) == nullptr);

    QTest::mouseClick(rig.button("outLayer_10"), Qt::LeftButton);   // é um item do alinhamento
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("out")});
    QCOMPARE(rig.posts().first().value(QStringLiteral("item")).toString(), QStringLiteral("i1"));
    QTest::mouseClick(rig.button("outLayer_14"), Qt::LeftButton);   // foi posto pela API: tira-se a camada
    QTRY_COMPARE(rig.fake.posts(QStringLiteral("/api/playout")).size(), 1);
    QCOMPARE(rig.fake.posts(QStringLiteral("/api/playout")).first().value(QStringLiteral("command")).toString(), QStringLiteral("stop"));
    QCOMPARE(rig.fake.posts(QStringLiteral("/api/playout")).first().value(QStringLiteral("layer")).toInt(), 14);
    // Clicar num botão não lhe dá o foco: o Espaço continua a ser do alinhamento.
    QVERIFY(!rig.button("outLayer_14")->hasFocus());
  }

  void alinhamentoVazioDizComoComecar() {
    Rig rig(/*withRundown=*/false);
    rig.show(rundownEvent({}, QString()));
    QTRY_VERIFY(rig.page.findChild<QLabel*>(QStringLiteral("listHint"))->text().contains(QStringLiteral("Adicionar item")));
    QVERIFY(!rig.button("takeButton")->isEnabled());
    QCOMPARE(rig.monitor("previewMonitor")->message(), QStringLiteral("Alinhamento vazio"));
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_Space);
    QTest::keyClick(rig.list(), Qt::Key_Delete);
    QTest::keyClick(rig.list(), Qt::Key_D, Qt::ControlModifier);
    rig.settle();
    QVERIFY(rig.commands().isEmpty());
  }

  void semMotorAPaginaFicaAEspera() {
    QTemporaryDir dir;
    QTcpServer closed;                       // uma porta onde não há motor nenhum
    QVERIFY(closed.listen(QHostAddress::LocalHost));
    const int port = closed.serverPort();
    closed.close();
    EngineClient client(port);
    OperatePage page(&client, dir.path());
    page.show();
    QVERIFY(!page.findChild<QPushButton*>(QStringLiteral("takeButton"))->isEnabled());
    QVERIFY(!page.findChild<QPushButton*>(QStringLiteral("clearButton"))->isEnabled());
    QVERIFY(!page.findChild<QListView*>(QStringLiteral("rundownList"))->isEnabled());
    QCOMPARE(page.findChild<QLabel*>(QStringLiteral("listHint"))->text(), QStringLiteral("À espera do motor."));
    QCOMPARE(page.findChild<MonitorView*>(QStringLiteral("previewMonitor"))->message(), QStringLiteral("À espera do motor"));
    QTRY_COMPARE(page.findChild<MonitorView*>(QStringLiteral("programMonitor"))->message(), QStringLiteral("À espera do motor"));
  }

  void asMargensEOXadrezFicamGuardadosPorMonitor() {
    QTemporaryDir dir;
    FakeEngine fake;
    {
      EngineClient client(fake.port());
      OperatePage page(&client, dir.path());
      QVERIFY(!page.findChild<MonitorView*>(QStringLiteral("previewMonitor"))->margins());
      QVERIFY(page.findChild<MonitorView*>(QStringLiteral("programMonitor"))->checker());
      page.findChild<QPushButton*>(QStringLiteral("previewMargins"))->click();
      page.findChild<QPushButton*>(QStringLiteral("programChecker"))->click();
      QVERIFY(page.findChild<MonitorView*>(QStringLiteral("previewMonitor"))->margins());
      QVERIFY(!page.findChild<MonitorView*>(QStringLiteral("programMonitor"))->checker());
    }
    EngineClient client(fake.port());
    OperatePage again(&client, dir.path());
    QVERIFY(again.findChild<MonitorView*>(QStringLiteral("previewMonitor"))->margins());
    QVERIFY(!again.findChild<MonitorView*>(QStringLiteral("programMonitor"))->margins());
    QVERIFY(!again.findChild<MonitorView*>(QStringLiteral("programMonitor"))->checker());
    QVERIFY(again.findChild<QPushButton*>(QStringLiteral("previewMargins"))->isChecked());
  }

  void umPedidoRecusadoApareceComOMotivo() {
    Rig rig;
    QSignalSpy failures(&rig.client, &EngineClient::requestFailed);
    rig.fake.failNextWith(422, R"({"error":"falta a imagem logo.png"})");
    rig.focus(rig.list());
    QTest::keyClick(rig.list(), Qt::Key_Space);
    QTRY_COMPARE(failures.count(), 1);
    QCOMPARE(failures[0][0].toString(), QStringLiteral("falta a imagem logo.png"));
    // E os pedidos seguintes continuam a sair.
    QTest::keyClick(rig.list(), Qt::Key_F5);
    QTRY_VERIFY(rig.commands().contains(QStringLiteral("toggle")));
  }
};

// ------------------------------------------------------------------------------------ janela de projetos

class EngineClientRundownTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void umAlinhamentoAntigoNaoPassaPorCimaDeUmMaisRecente() {
    FakeEngine fake;
    EngineClient client(fake.port());
    QTRY_VERIFY(client.connected());
    fake.pushEvent(R"({"event":"rundown","revision":7,"cursor":"i2","items":[]})");
    QTRY_COMPARE(client.rundown().value(QStringLiteral("cursor")).toString(), QStringLiteral("i2"));
    // Uma resposta HTTP que se atrasou traz a revisão 5: fica-se com a 7.
    fake.setRundown(R"({"revision":5,"cursor":"i1","items":[]})");
    QSignalSpy changes(&client, &EngineClient::rundownChanged);
    client.requestRundown();
    QVERIFY(fake.waitForRequest(2000));
    QTest::qWait(150);
    QCOMPARE(changes.count(), 0);
    QCOMPARE(client.rundown().value(QStringLiteral("cursor")).toString(), QStringLiteral("i2"));
    // Uma mais recente entra.
    fake.setRundown(R"({"revision":9,"cursor":"i3","items":[]})");
    client.requestRundown();
    QTRY_COMPARE(client.rundown().value(QStringLiteral("cursor")).toString(), QStringLiteral("i3"));
  }

  void osPedidosSaemPelaOrdemEmQueForamFeitos() {
    FakeEngine fake;
    EngineClient client(fake.port());
    QTRY_VERIFY(client.connected());
    QSignalSpy idle(&client, &EngineClient::commandsIdle);
    QStringList done;
    for (int i = 0; i < 12; i++)
      client.rundownCommand({{"command", "edit"}, {"n", i}}, [&done, i](const QJsonObject&) { done.append(QString::number(i)); });
    QCOMPARE(client.pendingCommands(), 12);
    QTRY_COMPARE(client.pendingCommands(), 0);
    QCOMPARE(done.size(), 12);
    const QList<QJsonObject> posts = fake.posts(QStringLiteral("/api/rundown"));
    QCOMPARE(posts.size(), 12);
    for (int i = 0; i < 12; i++) QCOMPARE(posts[i].value(QStringLiteral("n")).toInt(), i);
    QTRY_VERIFY(idle.count() >= 1);
  }
};

class ProjectsDialogTest : public QObject {
  Q_OBJECT
  static QByteArray twoProjects() {
    return R"j({"projects":[
      {"id":"evento","name":"Evento","rundowns":[{"id":"sabado","name":"Sábado","items":12,"error":""},{"id":"domingo","name":"Domingo","items":1,"error":""}]},
      {"id":"gala","name":"Gala","rundowns":[{"id":"alinhamento","name":"Alinhamento","items":0,"error":""},{"id":"partido","name":"partido","items":0,"error":"o ficheiro não é um alinhamento"}]}],
      "open":{"project":"evento","rundown":"sabado"}})j";
  }
  struct Rig {
    FakeEngine fake;
    EngineClient client;
    ProjectsDialog dialog;
    const QString kProjects = QStringLiteral("/api/projects");
    Rig() : client(fake.port()), dialog((fake.setProjects(twoProjects()), &client)) {
      QTRY_COMPARE(tree()->topLevelItemCount(), 2);
      fake.clearPosts();
    }
    QTreeWidget* tree() { return dialog.findChild<QTreeWidget*>(QStringLiteral("projectsTree")); }
    QPushButton* button(const char* name) { return dialog.findChild<QPushButton*>(QString::fromLatin1(name)); }
    void select(int project, int rundown = -1) {
      QTreeWidgetItem* top = tree()->topLevelItem(project);
      tree()->setCurrentItem(rundown < 0 ? top : top->child(rundown));
    }
    QStringList commands() const {
      QStringList names;
      for (const QJsonObject& body : fake.posts(kProjects)) names.append(body.value(QStringLiteral("command")).toString());
      return names;
    }
  };

 private Q_SLOTS:
  void mostraOsProjetosComOAbertoEscolhido() {
    Rig rig;
    QCOMPARE(rig.tree()->topLevelItem(0)->text(0), QStringLiteral("Evento"));
    QCOMPARE(rig.tree()->topLevelItem(0)->child(0)->text(0), QStringLiteral("Sábado · 12 itens · aberto"));
    QCOMPARE(rig.tree()->topLevelItem(0)->child(1)->text(0), QStringLiteral("Domingo · 1 item"));
    QCOMPARE(rig.tree()->topLevelItem(1)->child(1)->text(0), QStringLiteral("partido · não se consegue ler"));
    QCOMPARE(rig.tree()->currentItem(), rig.tree()->topLevelItem(0)->child(0));
    // O que está aberto não se abre outra vez nem se apaga.
    QVERIFY(!rig.button("openButton")->isEnabled());
    QVERIFY(!rig.button("deleteButton")->isEnabled());
    QVERIFY(rig.button("renameButton")->isEnabled());
    rig.select(0);                                       // o projeto que tem o alinhamento aberto
    QVERIFY(!rig.button("deleteButton")->isEnabled());
    rig.select(0, 1);
    QVERIFY(rig.button("openButton")->isEnabled()); QVERIFY(rig.button("deleteButton")->isEnabled());
    rig.select(1, 1);                                    // um ficheiro estragado só se pode apagar
    QVERIFY(!rig.button("openButton")->isEnabled()); QVERIFY(!rig.button("duplicateButton")->isEnabled()); QVERIFY(rig.button("deleteButton")->isEnabled());
  }

  void abrirPedeAoMotorEFechaAJanela() {
    Rig rig;
    rig.select(0, 1);
    QSignalSpy accepted(&rig.dialog, &QDialog::accepted);
    rig.button("openButton")->click();
    QTRY_COMPARE(accepted.count(), 1);
    const QJsonObject body = rig.fake.posts(rig.kProjects).first();
    QCOMPARE(body.value(QStringLiteral("command")).toString(), QStringLiteral("open"));
    QCOMPARE(body.value(QStringLiteral("project")).toString(), QStringLiteral("evento"));
    QCOMPARE(body.value(QStringLiteral("rundown")).toString(), QStringLiteral("domingo"));
  }

  void umProjetoNovoCriaSeEAbreSe() {
    Rig rig;
    rig.dialog.askName = [](const QString&, const QString&, const QString&) { return QStringLiteral("Gala de Sábado"); };
    QSignalSpy accepted(&rig.dialog, &QDialog::accepted);
    rig.button("newProjectButton")->click();
    QTRY_COMPARE(accepted.count(), 1);
    QCOMPARE(rig.commands().first(), QStringLiteral("create"));
    QVERIFY(rig.commands().contains(QStringLiteral("open")));
    QCOMPARE(rig.fake.posts(rig.kProjects).first().value(QStringLiteral("name")).toString(), QStringLiteral("Gala de Sábado"));
    for (const QJsonObject& body : rig.fake.posts(rig.kProjects))
      if (body.value(QStringLiteral("command")).toString() == QLatin1String("open")) QCOMPARE(body.value(QStringLiteral("project")).toString(), QStringLiteral("novo"));
  }

  void semNomeNaoSeCriaNada() {
    Rig rig;
    rig.dialog.askName = [](const QString&, const QString&, const QString&) { return QString(); };
    rig.button("newProjectButton")->click();
    rig.select(1);
    rig.button("newRundownButton")->click();
    rig.button("renameButton")->click();
    QTest::qWait(150);
    QVERIFY(rig.commands().isEmpty());
  }

  void mudarONomeDoQueEstaEscolhido() {
    Rig rig;
    QString offered;
    rig.dialog.askName = [&](const QString&, const QString&, const QString& initial) { offered = initial; return QStringLiteral("Domingo à tarde"); };
    rig.select(0, 1);
    rig.button("renameButton")->click();
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("rename-rundown")});
    QCOMPARE(offered, QStringLiteral("Domingo"));
    QCOMPARE(rig.fake.posts(rig.kProjects).first().value(QStringLiteral("name")).toString(), QStringLiteral("Domingo à tarde"));
    rig.fake.clearPosts();
    rig.select(1);
    rig.button("renameButton")->click();
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("rename")});
    QCOMPARE(rig.fake.posts(rig.kProjects).first().value(QStringLiteral("project")).toString(), QStringLiteral("gala"));
  }

  void apagarSoDepoisDeConfirmarComONome() {
    Rig rig;
    QString asked;
    bool answer = false;
    rig.dialog.confirm = [&](const QString& question) { asked = question; return answer; };
    rig.select(0, 1);
    rig.button("deleteButton")->click();
    QVERIFY(asked.contains(QStringLiteral("«Domingo»"))); QVERIFY(asked.contains(QStringLiteral("lixo")));
    QTest::qWait(100);
    QVERIFY(rig.commands().isEmpty());
    answer = true;
    rig.button("deleteButton")->click();
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("delete-rundown")});
    QCOMPARE(rig.fake.posts(rig.kProjects).first().value(QStringLiteral("rundown")).toString(), QStringLiteral("domingo"));
    rig.fake.clearPosts();
    rig.select(1);
    rig.button("deleteButton")->click();
    QVERIFY(asked.contains(QStringLiteral("«Gala»")));
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("delete")});
  }

  void duplicarUmAlinhamento() {
    Rig rig;
    rig.select(1, 0);
    rig.button("duplicateButton")->click();
    QTRY_COMPARE(rig.commands(), QStringList{QStringLiteral("duplicate-rundown")});
    QCOMPARE(rig.fake.posts(rig.kProjects).first().value(QStringLiteral("project")).toString(), QStringLiteral("gala"));
  }
};

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  int failed = 0;
  { MonitorViewTest test; failed += QTest::qExec(&test, argc, argv); }
  { RundownModelTest test; failed += QTest::qExec(&test, argc, argv); }
  { OperatePageTest test; failed += QTest::qExec(&test, argc, argv); }
  { EngineClientRundownTest test; failed += QTest::qExec(&test, argc, argv); }
  { ProjectsDialogTest test; failed += QTest::qExec(&test, argc, argv); }
  return failed;
}

#include "operate_page_test.moc"
