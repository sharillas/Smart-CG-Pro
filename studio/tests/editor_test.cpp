#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSignalSpy>
#include <QtTest>

#include <smartcg/core/scene_json.h>

#include "animation_presets.h"
#include "editor_page.h"
#include "engine_client.h"
#include "fake_engine.h"
#include "run_tests.h"
#include "scene_document.h"
#include "stage_view.h"

namespace {

QJsonObject parse(const char* json) {
  QJsonParseError error{};
  const QJsonDocument document = QJsonDocument::fromJson(QByteArray(json), &error);
  if (error.error != QJsonParseError::NoError) qFatal("JSON de teste inválido: %s", qPrintable(error.errorString()));
  return document.object();
}

// Uma cena pequena, sem animações: uma barra, um nome ligado ao campo f0 e um cargo ligado ao f1.
QJsonObject plainScene() {
  return parse(R"j({"format":"smartcg.scene","version":1,"id":"oraculo","name":"Oráculo","width":1920,"height":1080,"defaultLayer":10,
    "fields":[{"id":"f0","title":"Nome","type":"text","default":"Ana"},{"id":"f1","title":"Cargo","type":"text","default":"Chefe"}],
    "nodes":[{"id":"barra","kind":"rect","x":120,"y":820,"width":1100,"height":170,"fill":"#12355B"},
             {"id":"nome","kind":"text","x":170,"y":845,"field":"f0","text":"Ana","fontFamily":"Arial","fontSize":64,"color":"#FFFFFF"},
             {"id":"cargo","kind":"text","x":172,"y":925,"field":"f1","text":"Chefe","fontFamily":"Arial","fontSize":36,"color":"#CFE3F5"}]})j");
}

// O oráculo de exemplo que vai no instalador: escrito à mão, com a cena inteira a deslizar de baixo.
QJsonObject exampleScene() {
  QFile file(QStringLiteral(SMARTCG_SOURCE_EXEMPLOS "/cenas/oraculo-de-exemplo/scene.json"));
  if (!file.open(QIODevice::ReadOnly)) qFatal("não encontro a cena de exemplo");
  return QJsonDocument::fromJson(file.readAll()).object();
}

QJsonArray tracksOf(const QJsonObject& scene, const char* segment) {
  return scene.value(QStringLiteral("segments")).toObject().value(QLatin1String(segment)).toObject().value(QStringLiteral("tracks")).toArray();
}

double durationOf(const QJsonObject& scene, const char* segment) {
  return scene.value(QStringLiteral("segments")).toObject().value(QLatin1String(segment)).toObject().value(QStringLiteral("duration")).toDouble(-1);
}

// A pista de um nó para uma propriedade, como "de→para @início–fim curva"; vazio se não houver.
QString trackText(const QJsonObject& scene, const char* segment, const char* node, const char* property) {
  for (const auto& entry : tracksOf(scene, segment)) {
    const QJsonObject track = entry.toObject();
    if (track.value(QStringLiteral("node")).toString() != QLatin1String(node) || track.value(QStringLiteral("property")).toString() != QLatin1String(property)) continue;
    const QJsonArray keys = track.value(QStringLiteral("keys")).toArray();
    if (keys.size() != 2) return QStringLiteral("%1 chaves").arg(keys.size());
    const QJsonObject a = keys[0].toObject(), b = keys[1].toObject();
    return QStringLiteral("%1→%2 @%3–%4 %5").arg(a.value(QStringLiteral("v")).toDouble()).arg(b.value(QStringLiteral("v")).toDouble()).arg(a.value(QStringLiteral("t")).toDouble()).arg(b.value(QStringLiteral("t")).toDouble()).arg(b.value(QStringLiteral("ease")).toString());
  }
  return {};
}

QJsonObject choice(const char* preset, double duration = 0.4, double delay = 0, const char* ease = "easeOut", double distance = 80) {
  return {{"preset", QLatin1String(preset)}, {"duration", duration}, {"delay", delay}, {"ease", QLatin1String(ease)}, {"distance", distance}};
}

// O motor aceita esta cena? Devolve o motivo da recusa, ou vazio.
QString refusal(const QJsonObject& scene) {
  try {
    smartcg::parseScene(QJsonDocument(scene).toJson(QJsonDocument::Compact).toStdString());
    return {};
  } catch (const std::exception& e) {
    return QString::fromUtf8(e.what());
  }
}

void mouse(QWidget& widget, QEvent::Type type, const QPointF& at, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
  const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
  const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
  QMouseEvent event(type, at, widget.mapToGlobal(at), button, buttons, modifiers);
  QApplication::sendEvent(&widget, &event);
}

void drag(QWidget& widget, const QPointF& from, const QPointF& to) {
  mouse(widget, QEvent::MouseButtonPress, from);
  mouse(widget, QEvent::MouseMove, (from + to) / 2);
  mouse(widget, QEvent::MouseMove, to);
  mouse(widget, QEvent::MouseButtonRelease, to);
}

}  // namespace

class AnimationPresetsTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void asListasComecamPorNenhuma() {
    QCOMPARE(animation::presetsFor(QStringLiteral("in")).first().id, QStringLiteral("none"));
    QCOMPARE(animation::presetsFor(QStringLiteral("out")).first().id, QStringLiteral("none"));
    QCOMPARE(animation::presetsFor(QStringLiteral("in")).size(), 10);
    QCOMPARE(animation::presetsFor(QStringLiteral("out")).size(), 10);
    QCOMPARE(animation::easings().first().id, QStringLiteral("easeOut"));
  }

  void semNadaEscolhidoAEscolhaENenhumaComOsValoresPorOmissao() {
    const QJsonObject c = animation::choiceOf(plainScene(), QStringLiteral("nome"), QStringLiteral("in"));
    QCOMPARE(c.value(QStringLiteral("preset")).toString(), QStringLiteral("none"));
    QCOMPARE(c.value(QStringLiteral("duration")).toDouble(), 0.4);
    QCOMPARE(c.value(QStringLiteral("delay")).toDouble(), 0.0);
    QCOMPARE(c.value(QStringLiteral("distance")).toDouble(), 80.0);
    QCOMPARE(c.value(QStringLiteral("ease")).toString(), QStringLiteral("easeOut"));
  }

  void aparecerEscreveUmaPistaDeOpacidade() {
    const QJsonObject scene = animation::withChoice(plainScene(), QStringLiteral("nome"), QStringLiteral("in"), choice("fade"));
    QCOMPARE(tracksOf(scene, "in").size(), 1);
    QCOMPARE(trackText(scene, "in", "nome", "opacity"), QStringLiteral("0→1 @0–0.4 easeOut"));
    QCOMPARE(durationOf(scene, "in"), 0.4);
    QCOMPARE(tracksOf(scene, "out").size(), 0);
    QCOMPARE(durationOf(scene, "out"), 0.0);
    QCOMPARE(refusal(scene), QString());
  }

  void deslizarDeBaixoMoveEApareceEOAtrasoContaParaADuracao() {
    const QJsonObject scene = animation::withChoice(plainScene(), QStringLiteral("barra"), QStringLiteral("in"), choice("from-bottom", 0.5, 0.2, "easeInOut", 60));
    QCOMPARE(trackText(scene, "in", "barra", "offsetY"), QStringLiteral("60→0 @0.2–0.7 easeInOut"));
    QCOMPARE(trackText(scene, "in", "barra", "opacity"), QStringLiteral("0→1 @0.2–0.7 easeInOut"));
    QCOMPARE(durationOf(scene, "in"), 0.7);
    QCOMPARE(refusal(scene), QString());
  }

  void asQuatroDirecoesDeDeslize_data() {
    QTest::addColumn<QString>("segment");
    QTest::addColumn<QString>("preset");
    QTest::addColumn<QString>("property");
    QTest::addColumn<QString>("expected");
    QTest::newRow("de cima") << "in" << "from-top" << "offsetY" << "-80→0 @0–0.4 easeOut";
    QTest::newRow("da esquerda") << "in" << "from-left" << "offsetX" << "-80→0 @0–0.4 easeOut";
    QTest::newRow("da direita") << "in" << "from-right" << "offsetX" << "80→0 @0–0.4 easeOut";
    QTest::newRow("para baixo") << "out" << "to-bottom" << "offsetY" << "0→80 @0–0.4 easeOut";
    QTest::newRow("para cima") << "out" << "to-top" << "offsetY" << "0→-80 @0–0.4 easeOut";
    QTest::newRow("para a esquerda") << "out" << "to-left" << "offsetX" << "0→-80 @0–0.4 easeOut";
    QTest::newRow("para a direita") << "out" << "to-right" << "offsetX" << "0→80 @0–0.4 easeOut";
    QTest::newRow("revelar da esquerda") << "in" << "reveal-from-left" << "clipRight" << "1→0 @0–0.4 easeOut";
    QTest::newRow("revelar da direita") << "in" << "reveal-from-right" << "clipLeft" << "1→0 @0–0.4 easeOut";
    QTest::newRow("revelar de cima") << "in" << "reveal-from-top" << "clipBottom" << "1→0 @0–0.4 easeOut";
    QTest::newRow("revelar de baixo") << "in" << "reveal-from-bottom" << "clipTop" << "1→0 @0–0.4 easeOut";
    QTest::newRow("recolher para a esquerda") << "out" << "hide-to-left" << "clipRight" << "0→1 @0–0.4 easeOut";
    QTest::newRow("recolher para a direita") << "out" << "hide-to-right" << "clipLeft" << "0→1 @0–0.4 easeOut";
    QTest::newRow("recolher para cima") << "out" << "hide-to-top" << "clipBottom" << "0→1 @0–0.4 easeOut";
    QTest::newRow("recolher para baixo") << "out" << "hide-to-bottom" << "clipTop" << "0→1 @0–0.4 easeOut";
  }
  void asQuatroDirecoesDeDeslize() {
    QFETCH(QString, segment);
    QFETCH(QString, preset);
    QFETCH(QString, property);
    QFETCH(QString, expected);
    const QJsonObject scene = animation::withChoice(plainScene(), QStringLiteral("barra"), segment, choice(preset.toLatin1().constData()));
    QCOMPARE(trackText(scene, segment.toLatin1().constData(), "barra", property.toLatin1().constData()), expected);
    // Revelar e recolher não mexem na opacidade; deslizar mexe.
    QCOMPARE(tracksOf(scene, segment.toLatin1().constData()).size(), property.startsWith(QLatin1String("clip")) ? 1 : 2);
    QCOMPARE(refusal(scene), QString());
  }

  void todasAsEscolhasDasListasEscrevemPistas() {
    for (const QString& segment : {QStringLiteral("in"), QStringLiteral("out")})
      for (const animation::Preset& preset : animation::presetsFor(segment)) {
        const QJsonObject scene = animation::withChoice(plainScene(), QStringLiteral("nome"), segment, choice(preset.id.toLatin1().constData()));
        QCOMPARE(tracksOf(scene, segment.toLatin1().constData()).isEmpty(), preset.id == QLatin1String("none"));
        QCOMPARE(refusal(scene), QString());
      }
  }

  void aCenaInteiraEVariosNosJuntamAsPistasEADuracaoEADoMaisDemorado() {
    QJsonObject scene = animation::withChoice(plainScene(), QStringLiteral("*"), QStringLiteral("in"), choice("fade", 0.3));
    scene = animation::withChoice(scene, QStringLiteral("nome"), QStringLiteral("in"), choice("reveal-from-left", 0.5, 0.4));
    QCOMPARE(trackText(scene, "in", "*", "opacity"), QStringLiteral("0→1 @0–0.3 easeOut"));
    QCOMPARE(trackText(scene, "in", "nome", "clipRight"), QStringLiteral("1→0 @0.4–0.9 easeOut"));
    QCOMPARE(durationOf(scene, "in"), 0.9);
    QCOMPARE(refusal(scene), QString());
  }

  void voltarANenhumaTiraAsPistas() {
    QJsonObject scene = animation::withChoice(plainScene(), QStringLiteral("nome"), QStringLiteral("out"), choice("fade"));
    scene = animation::withChoice(scene, QStringLiteral("nome"), QStringLiteral("out"), choice("none"));
    QCOMPARE(tracksOf(scene, "out").size(), 0);
    QCOMPARE(durationOf(scene, "out"), 0.0);
  }

  void umaDuracaoAbsurdaNaoEscreveUmaPistaQueOMotorRecuse() {
    const QJsonObject scene = animation::withChoice(plainScene(), QStringLiteral("nome"), QStringLiteral("in"), choice("fade", 0, -3));
    QCOMPARE(trackText(scene, "in", "nome", "opacity"), QStringLiteral("0→1 @0–0.02 easeOut"));
    QCOMPARE(refusal(scene), QString());
  }

  void aCenaDeExemploEReconhecidaComoDeslizarDeBaixoEParaBaixo() {
    const QJsonObject scene = animation::adopted(exampleScene());
    const QJsonObject in = animation::choiceOf(scene, QStringLiteral("*"), QStringLiteral("in")), out = animation::choiceOf(scene, QStringLiteral("*"), QStringLiteral("out"));
    QCOMPARE(in.value(QStringLiteral("preset")).toString(), QStringLiteral("from-bottom"));
    QCOMPARE(in.value(QStringLiteral("distance")).toDouble(), 86.0);
    QCOMPARE(in.value(QStringLiteral("duration")).toDouble(), 0.4);
    QCOMPARE(in.value(QStringLiteral("ease")).toString(), QStringLiteral("easeOut"));
    QCOMPARE(out.value(QStringLiteral("preset")).toString(), QStringLiteral("to-bottom"));
    QCOMPARE(out.value(QStringLiteral("ease")).toString(), QStringLiteral("easeIn"));
    // Reconhecer não muda o que vai para o ar: refeitas, as pistas dizem o mesmo.
    const QJsonObject rebuilt = animation::withSegments(scene);
    for (const char* segment : {"in", "out"})
      for (const char* property : {"opacity", "offsetY"}) QCOMPARE(trackText(rebuilt, segment, "*", property), trackText(exampleScene(), segment, "*", property));
    QCOMPARE(durationOf(rebuilt, "in"), 0.4);
    QCOMPARE(refusal(rebuilt), QString());
  }

  void refazerAsPistasNaoApagaOCicloDaCena() {
    QJsonObject scene = plainScene();
    QJsonObject segments = scene.value(QStringLiteral("segments")).toObject();
    const QJsonObject loop{{"duration", 6.0}, {"tracks", QJsonArray{QJsonObject{{"node", "nome"}, {"property", "opacity"}, {"keys", QJsonArray{QJsonObject{{"t", 0.0}, {"v", 1.0}}, QJsonObject{{"t", 6.0}, {"v", 1.0}}}}}}}};
    segments.insert(QStringLiteral("loop"), loop);
    scene.insert(QStringLiteral("segments"), segments);
    const QJsonObject changed = animation::withChoice(scene, QStringLiteral("nome"), QStringLiteral("in"), choice("fade", 0.5, 0));
    QCOMPARE(changed.value(QStringLiteral("segments")).toObject().value(QStringLiteral("loop")).toObject(), loop);
    QCOMPARE(trackText(changed, "in", "nome", "opacity"), QStringLiteral("0→1 @0–0.5 easeOut"));
    QCOMPARE(refusal(changed), QString());
  }

  void reconheceCadaEscolhaQueElaPropriaEscreve() {
    for (const QString& segment : {QStringLiteral("in"), QStringLiteral("out")})
      for (const animation::Preset& preset : animation::presetsFor(segment)) {
        if (preset.id == QLatin1String("none")) continue;
        QJsonObject written = animation::withChoice(plainScene(), QStringLiteral("nome"), segment, choice(preset.id.toLatin1().constData(), 0.6, 0.1, "easeIn", 45));
        // Como se tivesse sido escrita à mão: sem nada guardado pelo editor.
        QJsonArray nodes = written.value(QStringLiteral("nodes")).toArray();
        for (qsizetype i = 0; i < nodes.size(); i++) {
          QJsonObject node = nodes[i].toObject();
          node.remove(QStringLiteral("editor"));
          nodes[i] = node;
        }
        written.insert(QStringLiteral("nodes"), nodes);
        const QJsonObject found = animation::choiceOf(animation::adopted(written), QStringLiteral("nome"), segment);
        QCOMPARE(found.value(QStringLiteral("preset")).toString(), preset.id);
        QVERIFY(qAbs(found.value(QStringLiteral("duration")).toDouble() - 0.6) < 1e-9);
        QVERIFY(qAbs(found.value(QStringLiteral("delay")).toDouble() - 0.1) < 1e-9);
        QCOMPARE(found.value(QStringLiteral("ease")).toString(), QStringLiteral("easeIn"));
      }
  }

  void oQueNaoEDaListaFicaComoPersonalizadaComAsPistasTalEQual() {
    QJsonObject scene = plainScene();
    const QJsonObject bounce = parse(R"j({"node":"nome","property":"scale","keys":[{"t":0,"v":0.5},{"t":0.2,"v":1.1,"ease":"easeOut"},{"t":0.3,"v":1}]})j");
    scene.insert(QStringLiteral("segments"), QJsonObject{{"in", QJsonObject{{"duration", 0.3}, {"tracks", QJsonArray{bounce}}}}});
    const QJsonObject adopted = animation::adopted(scene);
    QCOMPARE(animation::choiceOf(adopted, QStringLiteral("nome"), QStringLiteral("in")).value(QStringLiteral("preset")).toString(), QStringLiteral("custom"));
    // Mexer noutro nó não estraga a animação feita à mão.
    const QJsonObject edited = animation::withChoice(adopted, QStringLiteral("barra"), QStringLiteral("in"), choice("fade", 0.1));
    QCOMPARE(tracksOf(edited, "in").size(), 2);
    bool kept = false;
    for (const auto& entry : tracksOf(edited, "in")) kept = kept || entry.toObject() == bounce;
    QVERIFY(kept);
    QCOMPARE(durationOf(edited, "in"), 0.3);
    QCOMPARE(refusal(edited), QString());
  }

  void umaCenaQueJaPassouPeloEditorNaoEReconhecidaOutraVez() {
    const QJsonObject scene = animation::withChoice(plainScene(), QStringLiteral("nome"), QStringLiteral("in"), choice("fade"));
    QCOMPARE(animation::adopted(scene), scene);
  }
};

class SceneDocumentTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void abrirNaoDeixaNadaPorGravarNemNadaParaAnular() {
    SceneDocument document;
    QVERIFY(!document.isOpen());
    document.load(QStringLiteral("oraculo"), plainScene());
    QVERIFY(document.isOpen());
    QVERIFY(!document.dirty());
    QVERIFY(!document.canUndo());
    QCOMPARE(document.nodes().size(), 3);
    QCOMPARE(document.selected(), QString());
  }

  void mudarUmValorFicaPorGravarEAnularRepoe() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    QSignalSpy changed(&document, &SceneDocument::changed), dirty(&document, &SceneDocument::dirtyChanged);
    document.setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 200);
    QCOMPARE(document.node(QStringLiteral("barra")).value(QStringLiteral("x")).toInt(), 200);
    QVERIFY(document.dirty());
    QCOMPARE(changed.size(), 1);
    QCOMPARE(dirty.size(), 1);
    document.undo();
    QCOMPARE(document.node(QStringLiteral("barra")).value(QStringLiteral("x")).toInt(), 120);
    QVERIFY(!document.dirty());  // voltou ao que está gravado
    QVERIFY(document.canRedo());
    document.redo();
    QCOMPARE(document.node(QStringLiteral("barra")).value(QStringLiteral("x")).toInt(), 200);
  }

  void porOMesmoValorNaoContaComoAlteracao() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    QSignalSpy changed(&document, &SceneDocument::changed);
    document.setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 120);
    QCOMPARE(changed.size(), 0);
    QVERIFY(!document.canUndo());
  }

  void gravarMarcaOPontoEAnularDepoisDeGravarVoltaAFicarPorGravar() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 200);
    document.markSaved();
    QVERIFY(!document.dirty());
    document.undo();
    QVERIFY(document.dirty());
  }

  void umArrastoSaoMuitasAlteracoesEUmSoPassoDeAnular() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.setNodeValue(QStringLiteral("nome"), QStringLiteral("fontSize"), 70);
    document.beginGroup();
    for (int x = 130; x <= 300; x += 10) document.setNodeValues(QStringLiteral("barra"), QJsonObject{{"x", x}, {"y", 800}});
    document.endGroup();
    QCOMPARE(document.node(QStringLiteral("barra")).value(QStringLiteral("x")).toInt(), 300);
    document.undo();
    QCOMPARE(document.node(QStringLiteral("barra")).value(QStringLiteral("x")).toInt(), 120);
    QCOMPARE(document.node(QStringLiteral("barra")).value(QStringLiteral("y")).toInt(), 820);
    QCOMPARE(document.node(QStringLiteral("nome")).value(QStringLiteral("fontSize")).toInt(), 70);  // o passo anterior fica
    document.undo();
    QCOMPARE(document.node(QStringLiteral("nome")).value(QStringLiteral("fontSize")).toInt(), 64);
    QVERIFY(!document.canUndo());
  }

  void umArrastoQueNaoMexeEmNadaNaoDeixaUmPassoVazio() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.beginGroup();
    document.endGroup();
    QVERIFY(!document.canUndo());
  }

  void umaAlteracaoNovaEsqueceORefazer() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 200);
    document.undo();
    document.setNodeValue(QStringLiteral("barra"), QStringLiteral("y"), 10);
    QVERIFY(!document.canRedo());
  }

  void umValorNuloTiraAChave() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.setNodeValue(QStringLiteral("nome"), QStringLiteral("field"), QJsonValue());
    QVERIFY(!document.node(QStringLiteral("nome")).contains(QStringLiteral("field")));
  }

  void juntarElementosDaIdsLivresPoeOsPorCimaEEscolheOs() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    QCOMPARE(document.addNode(QStringLiteral("rect")), QStringLiteral("forma1"));
    QCOMPARE(document.addNode(QStringLiteral("rect")), QStringLiteral("forma2"));
    QCOMPARE(document.addNode(QStringLiteral("ellipse")), QStringLiteral("elipse1"));
    QCOMPARE(document.addNode(QStringLiteral("text")), QStringLiteral("texto1"));
    QCOMPARE(document.addNode(QStringLiteral("image"), QJsonObject{{"file", "assets/logo.png"}}), QStringLiteral("imagem1"));
    QCOMPARE(document.nodes().size(), 8);
    QCOMPARE(document.indexOf(QStringLiteral("imagem1")), 7);
    QCOMPARE(document.selected(), QStringLiteral("imagem1"));
    QCOMPARE(document.node(QStringLiteral("imagem1")).value(QStringLiteral("file")).toString(), QStringLiteral("assets/logo.png"));
    QCOMPARE(refusal(document.scene()), QString());  // o motor aceita os valores de partida
  }

  void numaCenaPequenaOsElementosNovosCabemLa() {
    SceneDocument document;
    QJsonObject small = plainScene();
    small.insert(QStringLiteral("width"), 640);
    small.insert(QStringLiteral("height"), 360);
    document.load(QStringLiteral("oraculo"), small);
    const QJsonObject shape = document.node(document.addNode(QStringLiteral("rect")));
    QVERIFY(shape.value(QStringLiteral("x")).toDouble() + shape.value(QStringLiteral("width")).toDouble() <= 640);
    QVERIFY(shape.value(QStringLiteral("y")).toDouble() + shape.value(QStringLiteral("height")).toDouble() <= 360);
  }

  void apagarUmElementoLevaAsSuasAnimacoesEASelecao() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.setAnimation(QStringLiteral("nome"), QStringLiteral("in"), choice("fade"));
    document.setAnimation(QStringLiteral("barra"), QStringLiteral("in"), choice("from-left"));
    document.select(QStringLiteral("nome"));
    QSignalSpy selection(&document, &SceneDocument::selectionChanged);
    document.removeNode(QStringLiteral("nome"));
    QCOMPARE(document.indexOf(QStringLiteral("nome")), -1);
    QCOMPARE(document.selected(), QString());
    QCOMPARE(selection.size(), 1);
    QCOMPARE(trackText(document.scene(), "in", "nome", "opacity"), QString());
    QCOMPARE(trackText(document.scene(), "in", "barra", "offsetX"), QStringLiteral("-80→0 @0–0.4 easeOut"));
    QCOMPARE(refusal(document.scene()), QString());  // uma pista de um nó que já não existe seria recusada
    document.undo();
    QCOMPARE(trackText(document.scene(), "in", "nome", "opacity"), QStringLiteral("0→1 @0–0.4 easeOut"));
  }

  void duplicarPoeACopiaLogoPorCimaComAAnimacaoDoOriginal() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.setNodeValue(QStringLiteral("barra"), QStringLiteral("name"), QStringLiteral("Fundo"));
    document.setAnimation(QStringLiteral("barra"), QStringLiteral("in"), choice("fade"));
    const QString copy = document.duplicateNode(QStringLiteral("barra"));
    QCOMPARE(copy, QStringLiteral("forma1"));
    QCOMPARE(document.indexOf(copy), 1);
    QCOMPARE(document.node(copy).value(QStringLiteral("x")).toInt(), 140);
    QCOMPARE(document.node(copy).value(QStringLiteral("name")).toString(), QStringLiteral("Fundo (cópia)"));
    QCOMPARE(document.selected(), copy);
    QCOMPARE(trackText(document.scene(), "in", "forma1", "opacity"), QStringLiteral("0→1 @0–0.4 easeOut"));
    QCOMPARE(refusal(document.scene()), QString());
  }

  void mudarAOrdemDosElementos() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.moveNode(QStringLiteral("barra"), 2);
    QCOMPARE(document.indexOf(QStringLiteral("barra")), 2);
    document.moveNode(QStringLiteral("barra"), 99);  // para lá do fim fica no fim
    QCOMPARE(document.indexOf(QStringLiteral("barra")), 2);
    document.moveNode(QStringLiteral("barra"), -5);
    QCOMPARE(document.indexOf(QStringLiteral("barra")), 0);
  }

  void camposJuntarMudarEApagar() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    const QString id = document.addField(QStringLiteral("Clube"));
    QCOMPARE(id, QStringLiteral("f2"));
    document.setFieldValue(id, QStringLiteral("default"), QStringLiteral("Sporting"));
    QCOMPARE(document.fields()[2].toObject().value(QStringLiteral("default")).toString(), QStringLiteral("Sporting"));
    QCOMPARE(document.fields()[2].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    // Apagar um campo: o texto que o usava fica sem campo, senão o motor recusava a cena.
    document.removeField(QStringLiteral("f0"));
    QCOMPARE(document.fields().size(), 2);
    QVERIFY(!document.node(QStringLiteral("nome")).contains(QStringLiteral("field")));
    QCOMPARE(document.node(QStringLiteral("cargo")).value(QStringLiteral("field")).toString(), QStringLiteral("f1"));
    QCOMPARE(refusal(document.scene()), QString());
    // O id que ficou livre volta a servir.
    QCOMPARE(document.addField(QStringLiteral("Outro")), QStringLiteral("f0"));
  }

  void oTextoPorOmissaoDeUmCampoEOTextoDosElementosLigadosAEle() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.setFieldValue(QStringLiteral("f0"), QStringLiteral("default"), QStringLiteral("Bruno"));
    QCOMPARE(document.node(QStringLiteral("nome")).value(QStringLiteral("text")).toString(), QStringLiteral("Bruno"));
    QCOMPARE(document.node(QStringLiteral("cargo")).value(QStringLiteral("text")).toString(), QStringLiteral("Chefe"));  // é de outro campo
    document.undo();  // um só passo repõe os dois
    QCOMPARE(document.field(QStringLiteral("f0")).value(QStringLiteral("default")).toString(), QStringLiteral("Ana"));
    QCOMPARE(document.node(QStringLiteral("nome")).value(QStringLiteral("text")).toString(), QStringLiteral("Ana"));
    // Mudar o título não mexe em texto nenhum.
    document.setFieldValue(QStringLiteral("f0"), QStringLiteral("title"), QStringLiteral("Nome completo"));
    QCOMPARE(document.node(QStringLiteral("nome")).value(QStringLiteral("text")).toString(), QStringLiteral("Ana"));
  }

  void ligarUmTextoAUmCampo() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    const QString text = document.addNode(QStringLiteral("text"), QJsonObject{{"text", "Golo!"}});
    // Um campo que já tem texto dá-o ao elemento.
    document.setNodeField(text, QStringLiteral("f1"));
    QCOMPARE(document.node(text).value(QStringLiteral("field")).toString(), QStringLiteral("f1"));
    QCOMPARE(document.node(text).value(QStringLiteral("text")).toString(), QStringLiteral("Chefe"));
    // Um campo ainda sem texto fica com o do elemento.
    const QString empty = document.addField(QStringLiteral("Marcador"));
    document.setNodeValue(text, QStringLiteral("text"), QStringLiteral("2 – 1"));
    document.setNodeField(text, empty);
    QCOMPARE(document.field(empty).value(QStringLiteral("default")).toString(), QStringLiteral("2 – 1"));
    QCOMPARE(document.node(text).value(QStringLiteral("text")).toString(), QStringLiteral("2 – 1"));
    // Desligar deixa o texto como está; um campo que não existe não se liga.
    document.setNodeField(text, QString());
    QVERIFY(!document.node(text).contains(QStringLiteral("field")));
    QCOMPARE(document.node(text).value(QStringLiteral("text")).toString(), QStringLiteral("2 – 1"));
    document.setNodeField(text, QStringLiteral("fantasma"));
    QVERIFY(!document.node(text).contains(QStringLiteral("field")));
    QCOMPARE(refusal(document.scene()), QString());
  }

  void abrirACenaDeExemploMostraAAnimacaoSemFicarPorGravar() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo-de-exemplo"), exampleScene());
    QVERIFY(!document.dirty());
    QCOMPARE(animation::choiceOf(document.scene(), QStringLiteral("*"), QStringLiteral("in")).value(QStringLiteral("preset")).toString(), QStringLiteral("from-bottom"));
    QCOMPARE(refusal(document.scene()), QString());
  }

  void escolherUmElementoQueNaoExisteNaoEscolheNenhum() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.select(QStringLiteral("nome"));
    QCOMPARE(document.selected(), QStringLiteral("nome"));
    document.select(QStringLiteral("fantasma"));
    QCOMPARE(document.selected(), QString());
  }

  void semCenaAbertaNadaMuda() {
    SceneDocument document;
    QSignalSpy changed(&document, &SceneDocument::changed);
    document.setSceneValue(QStringLiteral("name"), QStringLiteral("X"));
    QCOMPARE(document.addNode(QStringLiteral("rect")), QString());
    QCOMPARE(document.addField(QStringLiteral("Campo")), QString());
    document.setAnimation(QStringLiteral("*"), QStringLiteral("in"), choice("fade"));
    QCOMPARE(changed.size(), 0);
    QVERIFY(document.scene().isEmpty());
  }

  void fecharEsqueceTudo() {
    SceneDocument document;
    document.load(QStringLiteral("oraculo"), plainScene());
    document.setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 1);
    document.close();
    QVERIFY(!document.isOpen());
    QVERIFY(!document.dirty());
    QVERIFY(!document.canUndo());
  }
};

class StageViewTest : public QObject {
  Q_OBJECT

  // Um palco de 960×540 com a cena de 1920×1080: cada píxel do ecrã são dois da cena.
  static void setUp(StageView& view) {
    view.resize(960, 540);
    view.setSceneSize({1920, 1080});
    view.setBoxes({{QStringLiteral("barra"), QRectF(120, 820, 1100, 170), true, true},
                   {QStringLiteral("nome"), QRectF(170, 845, 400, 70), true, false},
                   {QStringLiteral("escondido"), QRectF(0, 0, 1920, 1080), false, true}});
  }

 private Q_SLOTS:
  void asCoordenadasDaCenaEDoEcra() {
    StageView view;
    setUp(view);
    QCOMPARE(view.toWidget(QRectF(120, 820, 1100, 170)), QRectF(60, 410, 550, 85));
    QCOMPARE(view.toScene(QPointF(60, 410)), QPointF(120, 820));
    // Uma cena 4:3 fica centrada, com faixas aos lados: 540/768 de escala, (960-720)/2 = 120 de margem.
    view.setSceneSize({1024, 768});
    QCOMPARE(view.toWidget(QRectF(0, 0, 1024, 768)), QRectF(120, 0, 720, 540));
    QCOMPARE(view.toScene(QPointF(120, 0)), QPointF(0, 0));
  }

  void oElementoDeCimaEOQueSeApanhaEOsEscondidosNaoContam() {
    StageView view;
    setUp(view);
    QCOMPARE(view.nodeAt(QPointF(100, 430)), QStringLiteral("nome"));   // dentro da barra e do nome
    QCOMPARE(view.nodeAt(QPointF(500, 480)), QStringLiteral("barra"));  // só na barra
    QCOMPARE(view.nodeAt(QPointF(900, 100)), QString());                // só no escondido
  }

  void clicarEscolheEClicarForaTiraASelecao() {
    StageView view;
    setUp(view);
    QSignalSpy clicked(&view, &StageView::nodeClicked), started(&view, &StageView::dragStarted);
    mouse(view, QEvent::MouseButtonPress, QPointF(500, 480));
    mouse(view, QEvent::MouseButtonRelease, QPointF(500, 480));
    QCOMPARE(clicked.size(), 1);
    QCOMPARE(clicked[0][0].toString(), QStringLiteral("barra"));
    mouse(view, QEvent::MouseButtonPress, QPointF(900, 100));
    mouse(view, QEvent::MouseButtonRelease, QPointF(900, 100));
    QCOMPARE(clicked[1][0].toString(), QString());
    QCOMPARE(started.size(), 0);  // um clique não é um arrasto
  }

  void arrastarMoveEmCoordenadasDaCena() {
    StageView view;
    setUp(view);
    QSignalSpy started(&view, &StageView::dragStarted), moved(&view, &StageView::moved), finished(&view, &StageView::dragFinished);
    drag(view, QPointF(500, 480), QPointF(530, 460));  // 30 px para a direita e 20 para cima no ecrã: 60 e 40 na cena
    QCOMPARE(started.size(), 1);
    QCOMPARE(started[0][0].toString(), QStringLiteral("barra"));
    QCOMPARE(moved.size(), 2);
    QCOMPARE(moved.last()[0].toString(), QStringLiteral("barra"));
    QCOMPARE(moved.last()[1].toPointF(), QPointF(180, 780));
    QCOMPARE(finished.size(), 1);
  }

  void umCliqueQueTremeUmPixelNaoMove() {
    StageView view;
    setUp(view);
    QSignalSpy moved(&view, &StageView::moved), started(&view, &StageView::dragStarted);
    mouse(view, QEvent::MouseButtonPress, QPointF(500, 480));
    mouse(view, QEvent::MouseMove, QPointF(501, 480));
    mouse(view, QEvent::MouseButtonRelease, QPointF(501, 480));
    QCOMPARE(moved.size(), 0);
    QCOMPARE(started.size(), 0);
  }

  void asPegasRedimensionamOElementoEscolhido() {
    StageView view;
    setUp(view);
    view.setSelected(QStringLiteral("barra"));
    QSignalSpy resized(&view, &StageView::resized), moved(&view, &StageView::moved);
    // Canto de baixo à direita da barra: (1220, 990) na cena, (610, 495) no ecrã.
    drag(view, QPointF(610, 495), QPointF(660, 505));
    QCOMPARE(moved.size(), 0);
    QCOMPARE(resized.last()[0].toString(), QStringLiteral("barra"));
    QCOMPARE(resized.last()[1].toRectF(), QRectF(120, 820, 1200, 190));
    // A pega da esquerda mexe no x e na largura, e não deixa a caixa virar do avesso.
    drag(view, QPointF(60, 452.5), QPointF(900, 452.5));
    QCOMPARE(resized.last()[1].toRectF(), QRectF(1219, 820, 1, 170));
    // A de cima só mexe na altura.
    drag(view, QPointF(335, 410), QPointF(335, 400));
    QCOMPARE(resized.last()[1].toRectF(), QRectF(120, 800, 1100, 190));
  }

  void umTextoNaoTemPegasArrastarPeloCantoMoveO() {
    StageView view;
    setUp(view);
    view.setSelected(QStringLiteral("nome"));
    QSignalSpy resized(&view, &StageView::resized), moved(&view, &StageView::moved);
    drag(view, QPointF(86, 423.5), QPointF(96, 433.5));  // junto ao canto de cima à esquerda do nome
    QCOMPARE(resized.size(), 0);
    QCOMPARE(moved.last()[0].toString(), QStringLiteral("nome"));
    QCOMPARE(moved.last()[1].toPointF(), QPointF(190, 865));
  }

  void oElementoEscolhidoArrastaSeMesmoTapadoPorOutro() {
    StageView view;
    setUp(view);
    view.setSelected(QStringLiteral("barra"));
    QSignalSpy clicked(&view, &StageView::nodeClicked), moved(&view, &StageView::moved);
    drag(view, QPointF(100, 430), QPointF(120, 430));  // por cima do nome, mas a barra é que está escolhida
    QCOMPARE(clicked.size(), 1);  // arrastou: o de cima não chega a ser escolhido
    QCOMPARE(clicked[0][0].toString(), QStringLiteral("barra"));
    QCOMPARE(moved.last()[0].toString(), QStringLiteral("barra"));
  }

  void umCliqueSemArrastarNumElementoPorCimaDoEscolhidoEscolheO() {
    StageView view;
    setUp(view);
    view.setSelected(QStringLiteral("barra"));
    QSignalSpy clicked(&view, &StageView::nodeClicked), started(&view, &StageView::dragStarted);
    mouse(view, QEvent::MouseButtonPress, QPointF(100, 430));  // por cima do nome, dentro da barra escolhida
    mouse(view, QEvent::MouseButtonRelease, QPointF(100, 430));
    QCOMPARE(clicked.last()[0].toString(), QStringLiteral("nome"));
    QCOMPARE(started.size(), 0);
    // Num sítio da barra sem nada por cima, o clique não muda nada.
    clicked.clear();
    mouse(view, QEvent::MouseButtonPress, QPointF(500, 480));
    mouse(view, QEvent::MouseButtonRelease, QPointF(500, 480));
    QCOMPARE(clicked.size(), 1);
    QCOMPARE(clicked[0][0].toString(), QStringLiteral("barra"));
  }

  void asSetasMovemUmPixelEDezComShift() {
    StageView view;
    setUp(view);
    QSignalSpy nudged(&view, &StageView::nudged), deleted(&view, &StageView::deleteRequested);
    QTest::keyClick(&view, Qt::Key_Left);
    QTest::keyClick(&view, Qt::Key_Down, Qt::ShiftModifier);
    QTest::keyClick(&view, Qt::Key_Delete);
    QCOMPARE(nudged.size(), 2);
    QCOMPARE(nudged[0][0].toInt(), -1);
    QCOMPARE(nudged[0][1].toInt(), 0);
    QCOMPARE(nudged[1][0].toInt(), 0);
    QCOMPARE(nudged[1][1].toInt(), 10);
    QCOMPARE(deleted.size(), 1);
  }

  void oBotaoDireitoNaoArrasta() {
    StageView view;
    setUp(view);
    QSignalSpy clicked(&view, &StageView::nodeClicked);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(500, 480), view.mapToGlobal(QPointF(500, 480)), Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &press);
    QCOMPARE(clicked.size(), 0);
  }
};


namespace {

const char* kEditorScenes = R"j({"scenes":[
  {"id":"oraculo","name":"Oráculo","defaultLayer":10,"width":1920,"height":1080,"fields":[]},
  {"id":"marcador","name":"Marcador","defaultLayer":12,"width":1920,"height":1080,"fields":[]}]})j";

// As caixas que o motor a fingir devolve para a cena dos testes.
const char* kBoxes = R"j({"ok":true,"width":1920,"height":1080,"nodes":[
  {"id":"barra","x":120,"y":820,"width":1100,"height":170},
  {"id":"nome","x":170,"y":850,"width":300,"height":60},
  {"id":"cargo","x":172,"y":930,"width":200,"height":36}]})j";

QByteArray sceneText(const QString& id, const QString& name, QJsonObject scene = plainScene()) {
  scene.insert(QStringLiteral("id"), id);
  scene.insert(QStringLiteral("name"), name);
  return QJsonDocument(scene).toJson(QJsonDocument::Compact);
}

struct EditorRig {
  QTemporaryDir dir;
  FakeEngine fake;
  EngineClient client;
  EditorPage page;
  const QString kEditor = QStringLiteral("/api/editor"), kScenes = QStringLiteral("/api/scenes");
  // As respostas às caixas de diálogo, e o que foi perguntado.
  QStringList asked, notices;
  EditorPage::Unsaved answer = EditorPage::Unsaved::Cancel;
  QString nameToGive, presetToGive;
  QJsonArray presetsOffered;
  int chooseCalls = 0;  // quantas vezes se perguntou: a lista de presets chega ao Editor por um pedido à parte
  bool confirmAnswer = true;

  EditorRig() : client(fake.port()), page(&client, dir.path()) {
    fake.setScenes(kEditorScenes);
    fake.setSceneText(QStringLiteral("oraculo"), sceneText(QStringLiteral("oraculo"), QStringLiteral("Oráculo")));
    fake.setSceneText(QStringLiteral("marcador"), sceneText(QStringLiteral("marcador"), QStringLiteral("Marcador")));
    fake.setEditorReply(kBoxes);
    page.chooseNewScene = [this](const QJsonArray& presets) {
      presetsOffered = presets;
      chooseCalls++;
      return EditorPage::NewScene{presetToGive, nameToGive};
    };
    page.confirm = [this](const QString& question) {
      asked.append(question);
      return confirmAnswer;
    };
    page.askUnsaved = [this](const QString& name) {
      asked.append(name);
      return answer;
    };
    page.askImageFile = [] { return QString(); };
    page.askVideoFile = [] { return QString(); };
    QObject::connect(&page, &EditorPage::notice, &page, [this](const QString& message) { notices.append(message); });
    page.resize(1500, 900);
    page.show();
    QVERIFY(QTest::qWaitForWindowExposed(&page));
    QTRY_VERIFY(client.connected());
    QTRY_COMPARE(sceneList()->count(), 2);
    settle();
    fake.clearPosts();
  }

  // Espera que tudo o que foi pedido ao motor tenha tido resposta.
  void settle() {
    QTRY_VERIFY(client.pendingCommands() == 0 && client.editorIdle());
    QCoreApplication::processEvents();
  }
  void open(const QString& id = QStringLiteral("oraculo")) {
    page.openScene(id);
    QTRY_COMPARE(page.document()->id(), id);
    QTRY_COMPARE(stage()->nodeAt(center("barra")), QStringLiteral("barra"));  // as caixas já chegaram
    settle();
  }
  SceneDocument* document() { return page.document(); }
  template <class T>
  T* find(const char* name) {
    return page.findChild<T*>(QString::fromLatin1(name));
  }
  QPushButton* button(const char* name) { return find<QPushButton>(name); }
  QListWidget* sceneList() { return find<QListWidget>("sceneList"); }
  QListWidget* layers() { return find<QListWidget>("layers"); }
  StageView* stage() { return find<StageView>("stage"); }
  // O centro, no ecrã, da caixa que o motor a fingir dá a este elemento.
  QPointF center(const char* id) {
    for (const auto& entry : QJsonDocument::fromJson(kBoxes).object().value(QStringLiteral("nodes")).toArray()) {
      const QJsonObject box = entry.toObject();
      if (box.value(QStringLiteral("id")).toString() != QLatin1String(id)) continue;
      return stage()->toWidget(QRectF(box.value(QStringLiteral("x")).toDouble(), box.value(QStringLiteral("y")).toDouble(), box.value(QStringLiteral("width")).toDouble(), box.value(QStringLiteral("height")).toDouble())).center();
    }
    return {};
  }
  QList<QJsonObject> shows() const {
    QList<QJsonObject> bodies;
    for (const QJsonObject& body : fake.posts(kEditor))
      if (body.value(QStringLiteral("command")).toString() == QLatin1String("show")) bodies.append(body);
    return bodies;
  }
  // O elemento tal como seguiu no último rascunho enviado ao motor.
  QJsonObject shown(const char* id) const {
    const QList<QJsonObject> all = shows();
    if (all.isEmpty()) return {};
    for (const auto& entry : all.last().value(QStringLiteral("scene")).toObject().value(QStringLiteral("nodes")).toArray())
      if (entry.toObject().value(QStringLiteral("id")).toString() == QLatin1String(id)) return entry.toObject();
    return {};
  }
  QStringList sceneCommands() const {
    QStringList names;
    for (const QJsonObject& body : fake.posts(kScenes)) names.append(body.value(QStringLiteral("command")).toString());
    return names;
  }
  void type(const char* name, const QString& text) {
    auto* edit = find<QLineEdit>(name);
    QVERIFY2(edit, name);
    edit->setText(text);
    Q_EMIT edit->editingFinished();
  }
  void choose(const char* name, const QVariant& data) {
    auto* combo = find<QComboBox>(name);
    QVERIFY2(combo, name);
    const int index = combo->findData(data);
    QVERIFY2(index >= 0, name);
    combo->setCurrentIndex(index);
    Q_EMIT combo->activated(index);
  }
  QJsonObject node(const char* id) { return document()->node(QString::fromLatin1(id)); }
};

}  // namespace

class EditorPageTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void aListaDeCenasAbreNumPainelEDeixaOPalcoAOcuparAEsquerda() {
    EditorRig rig;
    QPushButton* scenes = rig.button("scenesButton");
    QVERIFY(scenes);
    // A lista já não é uma coluna da página: vive num painel que abre por baixo do botão e fecha ao escolher.
    QVERIFY(rig.sceneList()->window() != &rig.page);
    QVERIFY(!rig.sceneList()->isVisible());
    QVERIFY(rig.stage()->mapTo(&rig.page, QPoint(0, 0)).x() < 60);  // o palco começa logo à esquerda
    scenes->click();
    QTRY_VERIFY(rig.sceneList()->isVisible());
    Q_EMIT rig.sceneList()->itemClicked(rig.sceneList()->item(1));
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("marcador"));
    QTRY_VERIFY(!rig.sceneList()->isVisible());
    // Nova, Duplicar e Apagar ficam na barra por cima do palco, não numa coluna.
    for (const char* name : {"newSceneButton", "duplicateSceneButton", "deleteSceneButton"}) {
      QPushButton* button = rig.button(name);
      QVERIFY2(button && button->isVisible(), name);
      QVERIFY2(button->mapTo(&rig.page, QPoint(0, 0)).y() < 80, name);
    }
  }

  void mostraAsCenasEAbrirUmaSegueParaOPalco() {
    EditorRig rig;
    QCOMPARE(rig.sceneList()->item(0)->text(), QStringLiteral("Oráculo"));
    QCOMPARE(rig.sceneList()->item(1)->text(), QStringLiteral("Marcador"));
    QCOMPARE(rig.stage()->message(), QStringLiteral("Escolha uma cena em «Cenas», ou crie uma nova."));
    QVERIFY(!rig.button("saveButton")->isEnabled());
    QVERIFY(!rig.button("addTextButton")->isEnabled());
    QVERIFY(!rig.button("deleteSceneButton")->isEnabled());

    Q_EMIT rig.sceneList()->itemClicked(rig.sceneList()->item(0));
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("oraculo"));
    QTRY_VERIFY(!rig.shows().isEmpty());
    const QJsonObject show = rig.shows().last();
    QCOMPARE(show.value(QStringLiteral("id")).toString(), QStringLiteral("oraculo"));
    QCOMPARE(show.value(QStringLiteral("segment")).toString(), QStringLiteral("hold"));
    QCOMPARE(show.value(QStringLiteral("scene")).toObject().value(QStringLiteral("nodes")).toArray().size(), 3);
    // O palco mostra a cena como um item novo a traz: os campos com o texto com que começam.
    QCOMPARE(show.value(QStringLiteral("fields")).toObject().value(QStringLiteral("f0")).toString(), QStringLiteral("Ana"));
    QCOMPARE(show.value(QStringLiteral("fields")).toObject().value(QStringLiteral("f1")).toString(), QStringLiteral("Chefe"));
    QCOMPARE(rig.sceneList()->currentRow(), 0);
    QCOMPARE(rig.find<QLabel>("editorTitle")->text(), QStringLiteral("Oráculo"));
    QCOMPARE(rig.stage()->message(), QString());
    // Os elementos: o de cima da lista é o último a ser desenhado; um texto ligado a um campo tem o nome do campo.
    QCOMPARE(rig.layers()->count(), 3);
    QCOMPARE(rig.layers()->item(0)->text(), QStringLiteral("T   Cargo"));
    QCOMPARE(rig.layers()->item(2)->text(), QStringLiteral("▭   barra"));
    QVERIFY(rig.button("addTextButton")->isEnabled());
    QVERIFY(!rig.button("saveButton")->isEnabled());  // abrir não deixa nada por gravar
  }

  void clicarNoPalcoEscolheOElementoEMostraAsSuasPropriedades() {
    EditorRig rig;
    rig.open();
    mouse(*rig.stage(), QEvent::MouseButtonPress, rig.center("barra"));
    mouse(*rig.stage(), QEvent::MouseButtonRelease, rig.center("barra"));
    QCOMPARE(rig.document()->selected(), QStringLiteral("barra"));
    QCOMPARE(rig.stage()->selected(), QStringLiteral("barra"));
    QCOMPARE(rig.layers()->currentRow(), 2);
    QCOMPARE(rig.find<QDoubleSpinBox>("xSpin")->value(), 120.0);
    QCOMPARE(rig.find<QDoubleSpinBox>("widthSpin")->value(), 1100.0);
    QCOMPARE(rig.find<QLineEdit>("fillEdit")->text(), QStringLiteral("#12355B"));
    QVERIFY(rig.find<QLineEdit>("fillEdit")->isVisibleTo(&rig.page));
    QVERIFY(!rig.find<QLineEdit>("textEdit")->isVisibleTo(&rig.page));  // um retângulo não tem texto

    mouse(*rig.stage(), QEvent::MouseButtonPress, rig.center("nome"));
    mouse(*rig.stage(), QEvent::MouseButtonRelease, rig.center("nome"));
    QCOMPARE(rig.document()->selected(), QStringLiteral("nome"));
    QVERIFY(rig.find<QLineEdit>("textEdit")->isVisibleTo(&rig.page));
    QCOMPARE(rig.find<QLineEdit>("textEdit")->text(), QStringLiteral("Ana"));
    QCOMPARE(rig.find<QComboBox>("fieldCombo")->currentData().toString(), QStringLiteral("f0"));
    QCOMPARE(rig.find<QDoubleSpinBox>("fontSizeSpin")->value(), 64.0);
    QVERIFY(!rig.find<QDoubleSpinBox>("widthSpin")->isVisibleTo(&rig.page));
    QVERIFY(!rig.find<QLineEdit>("fillEdit")->isVisibleTo(&rig.page));

    // Escolher na lista de elementos é o mesmo que clicar no palco.
    rig.layers()->setCurrentRow(0);
    QCOMPARE(rig.document()->selected(), QStringLiteral("cargo"));
    // Clicar fora de todos tira a seleção.
    mouse(*rig.stage(), QEvent::MouseButtonPress, rig.stage()->toWidget(QRectF(1800, 100, 2, 2)).center());
    mouse(*rig.stage(), QEvent::MouseButtonRelease, rig.stage()->toWidget(QRectF(1800, 100, 2, 2)).center());
    QCOMPARE(rig.document()->selected(), QString());
    QCOMPARE(rig.layers()->currentRow(), -1);
  }

  void mudarUmaPropriedadeSegueParaOPalcoEAnularRepoe() {
    EditorRig rig;
    rig.open();
    rig.document()->select(QStringLiteral("barra"));
    rig.fake.clearPosts();
    rig.find<QDoubleSpinBox>("xSpin")->setValue(200);
    QTRY_COMPARE(rig.shown("barra").value(QStringLiteral("x")).toDouble(), 200.0);
    QCOMPARE(rig.find<QLabel>("editorTitle")->text(), QStringLiteral("Oráculo  ·  por gravar"));
    QVERIFY(rig.button("saveButton")->isEnabled());
    QVERIFY(rig.page.hasUnsavedChanges());
    rig.button("undoButton")->click();
    QTRY_COMPARE(rig.shown("barra").value(QStringLiteral("x")).toDouble(), 120.0);
    QCOMPARE(rig.find<QDoubleSpinBox>("xSpin")->value(), 120.0);
    QVERIFY(!rig.button("saveButton")->isEnabled());
    QVERIFY(!rig.button("undoButton")->isEnabled());
    rig.button("redoButton")->click();
    QCOMPARE(rig.node("barra").value(QStringLiteral("x")).toDouble(), 200.0);
  }

  void asPropriedadesDeUmTexto() {
    EditorRig rig;
    rig.open();
    rig.document()->select(QStringLiteral("nome"));
    rig.type("textEdit", QStringLiteral("Bruno"));
    rig.type("nameEdit", QStringLiteral("Nome grande"));
    rig.type("colorEdit", QStringLiteral("ffcc00"));
    rig.choose("weightCombo", 700);
    rig.choose("alignCombo", QStringLiteral("center"));
    rig.find<QDoubleSpinBox>("fontSizeSpin")->setValue(72);
    rig.find<QDoubleSpinBox>("maxWidthSpin")->setValue(900);
    rig.find<QSpinBox>("opacitySpin")->setValue(50);
    const QJsonObject node = rig.node("nome");
    QCOMPARE(node.value(QStringLiteral("text")).toString(), QStringLiteral("Bruno"));
    // O nome está ligado ao campo f0: o que se escreveu é o texto com que o campo começa, e é o que vai para o palco.
    QCOMPARE(rig.document()->field(QStringLiteral("f0")).value(QStringLiteral("default")).toString(), QStringLiteral("Bruno"));
    QTRY_COMPARE(rig.shows().last().value(QStringLiteral("fields")).toObject().value(QStringLiteral("f0")).toString(), QStringLiteral("Bruno"));
    QCOMPARE(node.value(QStringLiteral("name")).toString(), QStringLiteral("Nome grande"));
    QCOMPARE(node.value(QStringLiteral("color")).toString(), QStringLiteral("#FFCC00"));
    QCOMPARE(node.value(QStringLiteral("fontWeight")).toInt(), 700);
    QCOMPARE(node.value(QStringLiteral("align")).toString(), QStringLiteral("center"));
    QCOMPARE(node.value(QStringLiteral("fontSize")).toDouble(), 72.0);
    QCOMPARE(node.value(QStringLiteral("maxWidth")).toDouble(), 900.0);
    QCOMPARE(node.value(QStringLiteral("opacity")).toDouble(), 0.5);
    QCOMPARE(rig.layers()->item(1)->text(), QStringLiteral("T   Nome grande"));
    QCOMPARE(refusal(rig.document()->scene()), QString());
    // Sem limite de largura e opaco: as chaves saem da cena em vez de ficarem a zero.
    rig.find<QDoubleSpinBox>("maxWidthSpin")->setValue(0);
    rig.find<QSpinBox>("opacitySpin")->setValue(100);
    QVERIFY(!rig.node("nome").contains(QStringLiteral("maxWidth")));
    QVERIFY(!rig.node("nome").contains(QStringLiteral("opacity")));
    // Um texto que corre precisa da largura máxima: sem ela o campo fica desligado e a chave sai da cena.
    QVERIFY(!rig.find<QDoubleSpinBox>("marqueeSpin")->isEnabled());
    rig.find<QDoubleSpinBox>("maxWidthSpin")->setValue(600);
    QVERIFY(rig.find<QDoubleSpinBox>("marqueeSpin")->isEnabled());
    rig.find<QDoubleSpinBox>("marqueeSpin")->setValue(140);
    QCOMPARE(rig.node("nome").value(QStringLiteral("marquee")).toDouble(), 140.0);
    QCOMPARE(refusal(rig.document()->scene()), QString());
    rig.find<QDoubleSpinBox>("maxWidthSpin")->setValue(0);
    QVERIFY(!rig.node("nome").contains(QStringLiteral("marquee")));
    QVERIFY(!rig.find<QDoubleSpinBox>("marqueeSpin")->isEnabled());
    QCOMPARE(refusal(rig.document()->scene()), QString());
    // Uma cor que não se percebe não entra: volta a que estava.
    rig.type("colorEdit", QStringLiteral("amarelo"));
    QCOMPARE(rig.node("nome").value(QStringLiteral("color")).toString(), QStringLiteral("#FFCC00"));
    QCOMPARE(rig.find<QLineEdit>("colorEdit")->text(), QStringLiteral("#FFCC00"));
  }

  void arrastarNoPalcoMoveOElementoEEUmSoPassoDeAnular() {
    EditorRig rig;
    rig.open();
    const QPointF from = rig.center("barra") + QPointF(200, 20), to = from + QPointF(31, -17);
    const QPointF delta = rig.stage()->toScene(to) - rig.stage()->toScene(from);
    drag(*rig.stage(), from, to);
    QCOMPARE(rig.document()->selected(), QStringLiteral("barra"));
    QCOMPARE(rig.node("barra").value(QStringLiteral("x")).toInt(), qRound(120 + delta.x()));
    QCOMPARE(rig.node("barra").value(QStringLiteral("y")).toInt(), qRound(820 + delta.y()));
    QTRY_COMPARE(rig.shown("barra").value(QStringLiteral("x")).toInt(), qRound(120 + delta.x()));
    rig.button("undoButton")->click();
    QCOMPARE(rig.node("barra").value(QStringLiteral("x")).toInt(), 120);
    QCOMPARE(rig.node("barra").value(QStringLiteral("y")).toInt(), 820);
    QVERIFY(!rig.document()->canUndo());
  }

  void asPegasMudamOTamanho() {
    EditorRig rig;
    rig.open();
    rig.document()->select(QStringLiteral("barra"));
    const QPointF corner = rig.stage()->toWidget(QRectF(120, 820, 1100, 170)).bottomRight(), to = corner + QPointF(24, 12);
    const QPointF delta = rig.stage()->toScene(to) - rig.stage()->toScene(corner);
    drag(*rig.stage(), corner, to);
    QCOMPARE(rig.node("barra").value(QStringLiteral("x")).toInt(), 120);
    QCOMPARE(rig.node("barra").value(QStringLiteral("width")).toInt(), qRound(1220 + delta.x()) - 120);
    QCOMPARE(rig.node("barra").value(QStringLiteral("height")).toInt(), qRound(990 + delta.y()) - 820);
    rig.button("undoButton")->click();
    QCOMPARE(rig.node("barra").value(QStringLiteral("width")).toInt(), 1100);
  }

  void asSetasMovemEDeleteApagaOElementoEscolhido() {
    EditorRig rig;
    rig.open();
    rig.document()->select(QStringLiteral("nome"));
    QTest::keyClick(rig.stage(), Qt::Key_Right, Qt::ShiftModifier);
    QTest::keyClick(rig.stage(), Qt::Key_Up);
    QCOMPARE(rig.node("nome").value(QStringLiteral("x")).toInt(), 180);
    QCOMPARE(rig.node("nome").value(QStringLiteral("y")).toInt(), 844);
    QTest::keyClick(rig.stage(), Qt::Key_Delete);
    QCOMPARE(rig.document()->nodes().size(), 2);
    QCOMPARE(rig.document()->selected(), QString());
    // Sem nada escolhido as setas não fazem nada.
    QTest::keyClick(rig.stage(), Qt::Key_Left);
    QCOMPARE(rig.node("barra").value(QStringLiteral("x")).toInt(), 120);
  }

  void juntarOrdenarEsconderDuplicarEApagarElementos() {
    EditorRig rig;
    rig.open();
    QVERIFY(!rig.button("deleteButton")->isEnabled());
    rig.button("addTextButton")->click();
    QCOMPARE(rig.document()->nodes().size(), 4);
    QCOMPARE(rig.document()->selected(), QStringLiteral("texto1"));
    QCOMPARE(rig.layers()->currentRow(), 0);
    QVERIFY(!rig.button("upButton")->isEnabled());  // já é o de cima
    rig.button("downButton")->click();
    QCOMPARE(rig.document()->indexOf(QStringLiteral("texto1")), 2);
    QCOMPARE(rig.layers()->currentRow(), 1);
    rig.button("upButton")->click();
    QCOMPARE(rig.document()->indexOf(QStringLiteral("texto1")), 3);

    rig.button("hideButton")->click();
    QCOMPARE(rig.node("texto1").value(QStringLiteral("visible")), QJsonValue(false));
    QCOMPARE(rig.button("hideButton")->text(), QStringLiteral("Mostrar"));
    QVERIFY(rig.layers()->item(0)->text().endsWith(QStringLiteral("(escondido)")));
    rig.button("hideButton")->click();
    QVERIFY(!rig.node("texto1").contains(QStringLiteral("visible")));

    rig.button("addRectButton")->click();
    rig.button("addEllipseButton")->click();
    QCOMPARE(rig.document()->selected(), QStringLiteral("elipse1"));
    rig.button("duplicateButton")->click();
    QCOMPARE(rig.document()->selected(), QStringLiteral("elipse2"));
    QCOMPARE(rig.document()->nodes().size(), 7);
    rig.button("deleteButton")->click();
    QCOMPARE(rig.document()->nodes().size(), 6);
    QCOMPARE(refusal(rig.document()->scene()), QString());
  }

  void gravarEnviaACenaEDeixaDeEstarPorGravar() {
    EditorRig rig;
    rig.open();
    rig.document()->select(QStringLiteral("barra"));
    rig.find<QDoubleSpinBox>("xSpin")->setValue(200);
    rig.settle();
    QSignalSpy unsaved(&rig.page, &EditorPage::unsavedChanged);
    rig.button("saveButton")->click();
    QTRY_COMPARE(rig.sceneCommands(), QStringList{QStringLiteral("save")});
    const QJsonObject body = rig.fake.posts(rig.kScenes).first();
    QCOMPARE(body.value(QStringLiteral("id")).toString(), QStringLiteral("oraculo"));
    QCOMPARE(body.value(QStringLiteral("scene")).toObject().value(QStringLiteral("nodes")).toArray()[0].toObject().value(QStringLiteral("x")).toDouble(), 200.0);
    QTRY_VERIFY(!rig.page.hasUnsavedChanges());
    QVERIFY(!rig.button("saveButton")->isEnabled());
    QCOMPARE(rig.find<QLabel>("editorTitle")->text(), QStringLiteral("Oráculo"));
    QCOMPARE(unsaved.last()[0].toBool(), false);
    QVERIFY(rig.document()->canUndo());  // gravar não esquece o histórico
  }

  void seOMotorRecusarGravarACenaContinuaPorGravar() {
    EditorRig rig;
    rig.open();
    rig.document()->select(QStringLiteral("barra"));
    rig.find<QDoubleSpinBox>("xSpin")->setValue(200);
    rig.settle();
    QSignalSpy failed(&rig.client, &EngineClient::requestFailed);
    rig.fake.failNextWith(422, R"({"error":"nodes[0].fill: cor inválida"})");
    rig.button("saveButton")->click();
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0][0].toString(), QStringLiteral("nodes[0].fill: cor inválida"));
    QVERIFY(rig.page.hasUnsavedChanges());
    QVERIFY(rig.button("saveButton")->isEnabled());
  }

  void trocarDeCenaComAlteracoesPorGravarPergunta() {
    EditorRig rig;
    rig.open();
    rig.document()->setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 300);
    rig.settle();
    rig.fake.clearPosts();

    rig.answer = EditorPage::Unsaved::Cancel;  // continuar a editar
    Q_EMIT rig.sceneList()->itemClicked(rig.sceneList()->item(1));
    QCOMPARE(rig.asked, QStringList{QStringLiteral("Oráculo")});
    QTest::qWait(200);  // se a outra cena tivesse sido pedida, já tinha chegado
    QCOMPARE(rig.document()->id(), QStringLiteral("oraculo"));
    QVERIFY(rig.page.hasUnsavedChanges());
    QCOMPARE(rig.sceneList()->currentRow(), 0);  // a lista continua a mostrar a cena aberta

    rig.answer = EditorPage::Unsaved::Discard;  // não gravar
    rig.page.openScene(QStringLiteral("marcador"));
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("marcador"));
    QVERIFY(!rig.page.hasUnsavedChanges());
    QVERIFY(rig.sceneCommands().isEmpty());
    QCOMPARE(rig.sceneList()->currentRow(), 1);

    rig.document()->setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 400);
    rig.answer = EditorPage::Unsaved::Save;  // gravar e só depois trocar
    rig.page.openScene(QStringLiteral("oraculo"));
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("oraculo"));
    QCOMPARE(rig.sceneCommands(), QStringList{QStringLiteral("save")});
    QCOMPARE(rig.fake.posts(rig.kScenes).first().value(QStringLiteral("id")).toString(), QStringLiteral("marcador"));
    QCOMPARE(rig.asked.size(), 3);

    // Sem alterações não se pergunta nada.
    rig.page.openScene(QStringLiteral("marcador"));
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("marcador"));
    QCOMPARE(rig.asked.size(), 3);
  }

  void seGravarFalharAoTrocarDeCenaFicaSeNaMesma() {
    EditorRig rig;
    rig.open();
    rig.document()->setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 300);
    rig.settle();
    rig.answer = EditorPage::Unsaved::Save;
    QSignalSpy failed(&rig.client, &EngineClient::requestFailed);
    rig.fake.failNextWith(422, R"({"error":"a cena tem erros"})");
    rig.page.openScene(QStringLiteral("marcador"));
    QTRY_COMPARE(failed.size(), 1);
    QTest::qWait(200);  // se a outra cena tivesse sido pedida, já tinha chegado
    QCOMPARE(rig.document()->id(), QStringLiteral("oraculo"));
    QVERIFY(rig.page.hasUnsavedChanges());
  }

  void novaCenaPedeONomeCriaAEAbreA() {
    EditorRig rig;
    rig.nameToGive = QString();  // cancelou a pergunta
    rig.button("newSceneButton")->click();
    QTRY_COMPARE(rig.chooseCalls, 1);
    rig.settle();
    QVERIFY(rig.sceneCommands().isEmpty());

    rig.nameToGive = QStringLiteral("Rodapé");
    rig.fake.setScenesReply(R"({"ok":true,"id":"rodape"})");
    QJsonObject empty = plainScene();
    empty.insert(QStringLiteral("nodes"), QJsonArray());
    empty.insert(QStringLiteral("fields"), QJsonArray());
    rig.fake.setSceneText(QStringLiteral("rodape"), sceneText(QStringLiteral("rodape"), QStringLiteral("Rodapé"), empty));
    rig.button("newSceneButton")->click();
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("rodape"));
    QCOMPARE(rig.sceneCommands(), QStringList{QStringLiteral("create")});
    QCOMPARE(rig.fake.posts(rig.kScenes).first().value(QStringLiteral("name")).toString(), QStringLiteral("Rodapé"));
    QCOMPARE(rig.layers()->count(), 0);
    QCOMPARE(rig.find<QLabel>("editorTitle")->text(), QStringLiteral("Rodapé"));
  }

  void novaCenaAPartirDeUmPresetEnviaOPresetEOMotorDevolveACena() {
    EditorRig rig;
    rig.fake.setPresets(R"({"presets":[{"id":"biblioteca/barra","name":"Barra","category":"Oráculos","description":"x","width":1920,"height":1080,"user":false,"fields":[],"scene":{}}]})");
    rig.presetToGive = QStringLiteral("biblioteca/barra");
    rig.nameToGive = QStringLiteral("Oráculo do Jogo");
    rig.fake.setScenesReply(R"({"ok":true,"id":"oraculo-do-jogo"})");
    rig.fake.setSceneText(QStringLiteral("oraculo-do-jogo"), sceneText(QStringLiteral("oraculo-do-jogo"), QStringLiteral("Oráculo do Jogo")));
    rig.button("newSceneButton")->click();
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("oraculo-do-jogo"));
    QCOMPARE(rig.presetsOffered.size(), 1);  // o Editor pediu a lista ao motor e deu-a a quem escolhe
    const QJsonObject body = rig.fake.posts(rig.kScenes).first();
    QCOMPARE(body.value(QStringLiteral("command")).toString(), QStringLiteral("create"));
    QCOMPARE(body.value(QStringLiteral("preset")).toString(), QStringLiteral("biblioteca/barra"));
    QCOMPARE(body.value(QStringLiteral("name")).toString(), QStringLiteral("Oráculo do Jogo"));
  }

  void novaCenaEmBrancoNaoLevaPreset() {
    EditorRig rig;
    rig.presetToGive = QString();
    rig.nameToGive = QStringLiteral("Rodapé");
    rig.fake.setScenesReply(R"({"ok":true,"id":"rodape"})");
    rig.fake.setSceneText(QStringLiteral("rodape"), sceneText(QStringLiteral("rodape"), QStringLiteral("Rodapé")));
    rig.button("newSceneButton")->click();
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("rodape"));
    QVERIFY(!rig.fake.posts(rig.kScenes).first().contains(QStringLiteral("preset")));
  }

  void duplicarEApagarACenaAberta() {
    EditorRig rig;
    rig.open();
    rig.fake.setScenesReply(R"({"ok":true,"id":"oraculo-2"})");
    rig.fake.setSceneText(QStringLiteral("oraculo-2"), sceneText(QStringLiteral("oraculo-2"), QStringLiteral("Oráculo (cópia)")));
    rig.button("duplicateSceneButton")->click();
    QTRY_COMPARE(rig.document()->id(), QStringLiteral("oraculo-2"));
    QCOMPARE(rig.sceneCommands(), QStringList{QStringLiteral("duplicate")});
    QCOMPARE(rig.fake.posts(rig.kScenes).first().value(QStringLiteral("id")).toString(), QStringLiteral("oraculo"));
    rig.settle();
    rig.fake.clearPosts();

    rig.confirmAnswer = false;  // afinal não
    rig.button("deleteSceneButton")->click();
    rig.settle();
    QVERIFY(rig.asked.last().contains(QStringLiteral("«Oráculo (cópia)»")));
    QVERIFY(rig.sceneCommands().isEmpty());

    rig.confirmAnswer = true;
    rig.button("deleteSceneButton")->click();
    QTRY_VERIFY(!rig.document()->isOpen());
    QCOMPARE(rig.sceneCommands(), QStringList{QStringLiteral("delete")});
    QCOMPARE(rig.fake.posts(rig.kScenes).first().value(QStringLiteral("id")).toString(), QStringLiteral("oraculo-2"));
    // O palco fica vazio, no motor e no Studio.
    QTRY_VERIFY(!rig.fake.posts(rig.kEditor).isEmpty());
    QCOMPARE(rig.fake.posts(rig.kEditor).last().value(QStringLiteral("command")).toString(), QStringLiteral("clear"));
    QCOMPARE(rig.stage()->message(), QStringLiteral("Escolha uma cena em «Cenas», ou crie uma nova."));
    QCOMPARE(rig.layers()->count(), 0);
    QVERIFY(!rig.button("saveButton")->isEnabled());
  }

  void aAnimacaoEDaCenaInteiraOuDoElementoEscolhido() {
    EditorRig rig;
    rig.open();
    QVERIFY(rig.find<QLabel>("animationTitle")->text().contains(QStringLiteral("cena inteira")));
    QVERIFY(!rig.find<QDoubleSpinBox>("inDuration")->isEnabled());  // sem animação não há duração para acertar
    rig.choose("inPreset", QStringLiteral("fade"));
    QCOMPARE(trackText(rig.document()->scene(), "in", "*", "opacity"), QStringLiteral("0→1 @0–0.4 easeOut"));
    QVERIFY(rig.find<QDoubleSpinBox>("inDuration")->isEnabled());
    QVERIFY(!rig.find<QDoubleSpinBox>("inDistance")->isEnabled());  // aparecer não desliza
    rig.find<QDoubleSpinBox>("inDuration")->setValue(0.8);
    rig.choose("inEase", QStringLiteral("linear"));
    QCOMPARE(trackText(rig.document()->scene(), "in", "*", "opacity"), QStringLiteral("0→1 @0–0.8 linear"));

    rig.document()->select(QStringLiteral("nome"));
    QVERIFY(rig.find<QLabel>("animationTitle")->text().contains(QStringLiteral("elemento escolhido")));
    QCOMPARE(rig.find<QComboBox>("inPreset")->currentData().toString(), QStringLiteral("none"));  // o nome ainda não tem animação
    rig.choose("outPreset", QStringLiteral("to-left"));
    rig.find<QDoubleSpinBox>("outDistance")->setValue(200);
    rig.find<QDoubleSpinBox>("outDelay")->setValue(0.1);
    QCOMPARE(trackText(rig.document()->scene(), "out", "nome", "offsetX"), QStringLiteral("0→-200 @0.1–0.5 easeOut"));
    QVERIFY(rig.find<QDoubleSpinBox>("outDistance")->isEnabled());
    // A da cena inteira continua lá, e os painéis mostram outra vez a dela quando se tira a seleção.
    QCOMPARE(trackText(rig.document()->scene(), "in", "*", "opacity"), QStringLiteral("0→1 @0–0.8 linear"));
    rig.document()->select(QString());
    QCOMPARE(rig.find<QComboBox>("inPreset")->currentData().toString(), QStringLiteral("fade"));
    QCOMPARE(rig.find<QDoubleSpinBox>("inDuration")->value(), 0.8);
    QCOMPARE(rig.find<QComboBox>("outPreset")->currentData().toString(), QStringLiteral("none"));
    QCOMPARE(refusal(rig.document()->scene()), QString());
    QTRY_COMPARE(tracksOf(rig.shows().last().value(QStringLiteral("scene")).toObject(), "out").size(), 2);
  }

  void umaAnimacaoFeitaAMaoApareceNaListaEFicaComoEsta() {
    EditorRig rig;
    QJsonObject scene = plainScene();
    const QJsonObject bounce = parse(R"j({"node":"nome","property":"scale","keys":[{"t":0,"v":0.5},{"t":0.2,"v":1.1,"ease":"easeOut"},{"t":0.3,"v":1}]})j");
    scene.insert(QStringLiteral("segments"), QJsonObject{{"in", QJsonObject{{"duration", 0.3}, {"tracks", QJsonArray{bounce}}}}});
    rig.fake.setSceneText(QStringLiteral("oraculo"), sceneText(QStringLiteral("oraculo"), QStringLiteral("Oráculo"), scene));
    rig.open();
    rig.document()->select(QStringLiteral("nome"));
    QCOMPARE(rig.find<QComboBox>("inPreset")->currentData().toString(), QStringLiteral("custom"));
    QVERIFY(!rig.find<QDoubleSpinBox>("inDuration")->isEnabled());
    QVERIFY(!rig.page.hasUnsavedChanges());
    rig.document()->select(QStringLiteral("barra"));
    QCOMPARE(rig.find<QComboBox>("inPreset")->findData(QStringLiteral("custom")), -1);  // só aparece em quem a tem
    rig.choose("inPreset", QStringLiteral("fade"));
    bool kept = false;
    for (const auto& entry : tracksOf(rig.document()->scene(), "in")) kept = kept || entry.toObject() == bounce;
    QVERIFY(kept);
  }

  void camposJuntarDarNomeLigarAUmTextoEApagar() {
    EditorRig rig;
    rig.open();
    rig.button("addFieldButton")->click();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);  // as linhas antigas já foram embora
    QCOMPARE(rig.document()->fields().size(), 3);
    QVERIFY(rig.find<QLineEdit>("fieldTitle_f2") != nullptr);
    rig.type("fieldTitle_f2", QStringLiteral("Clube"));
    rig.type("fieldDefault_f2", QStringLiteral("Sporting"));
    QCOMPARE(rig.document()->fields()[2].toObject().value(QStringLiteral("title")).toString(), QStringLiteral("Clube"));
    QCOMPARE(rig.document()->fields()[2].toObject().value(QStringLiteral("default")).toString(), QStringLiteral("Sporting"));
    // As linhas não foram refeitas por se escrever nelas: o campo de texto é o mesmo.
    const QPointer<QLineEdit> title = rig.find<QLineEdit>("fieldTitle_f2");
    rig.type("fieldTitle_f0", QStringLiteral("Nome completo"));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(title);  // continua vivo: quem estivesse a escrever nele não perdia o cursor
    QCOMPARE(rig.find<QLineEdit>("fieldTitle_f2"), title.data());

    rig.document()->select(QStringLiteral("nome"));
    QCOMPARE(rig.find<QComboBox>("fieldCombo")->count(), 4);  // nenhum, e os três campos
    rig.choose("fieldCombo", QStringLiteral("f2"));
    QCOMPARE(rig.node("nome").value(QStringLiteral("field")).toString(), QStringLiteral("f2"));
    QCOMPARE(rig.node("nome").value(QStringLiteral("text")).toString(), QStringLiteral("Sporting"));  // o texto passa a ser o do campo
    QCOMPARE(rig.find<QLineEdit>("textEdit")->text(), QStringLiteral("Sporting"));
    QCOMPARE(rig.layers()->item(1)->text(), QStringLiteral("T   Clube"));
    // Mudar o texto do campo na lista de campos muda o texto do elemento ligado.
    rig.type("fieldDefault_f2", QStringLiteral("Benfica"));
    QCOMPARE(rig.node("nome").value(QStringLiteral("text")).toString(), QStringLiteral("Benfica"));
    QCOMPARE(rig.find<QLineEdit>("textEdit")->text(), QStringLiteral("Benfica"));
    rig.choose("fieldCombo", QString());
    QVERIFY(!rig.node("nome").contains(QStringLiteral("field")));
    // Sem campo, o texto é só do elemento.
    rig.type("textEdit", QStringLiteral("Texto fixo"));
    QCOMPARE(rig.node("nome").value(QStringLiteral("text")).toString(), QStringLiteral("Texto fixo"));
    QCOMPARE(rig.document()->field(QStringLiteral("f2")).value(QStringLiteral("default")).toString(), QStringLiteral("Benfica"));
    rig.choose("fieldCombo", QStringLiteral("f2"));

    rig.button("fieldDelete_f2")->click();
    QCOMPARE(rig.document()->fields().size(), 2);
    QVERIFY(!rig.node("nome").contains(QStringLiteral("field")));
    QTRY_VERIFY(rig.find<QLineEdit>("fieldTitle_f2") == nullptr);
    QCOMPARE(rig.find<QComboBox>("fieldCombo")->count(), 3);
    QCOMPARE(refusal(rig.document()->scene()), QString());
  }

  void oNomeEOTamanhoDaCena() {
    EditorRig rig;
    rig.open();
    QCOMPARE(rig.find<QLineEdit>("sceneNameEdit")->text(), QStringLiteral("Oráculo"));
    rig.type("sceneNameEdit", QStringLiteral("Oráculo largo"));
    rig.find<QSpinBox>("sceneWidthSpin")->setValue(3840);
    rig.find<QSpinBox>("sceneHeightSpin")->setValue(2160);
    rig.find<QSpinBox>("sceneLayerSpin")->setValue(7);
    const QJsonObject scene = rig.document()->scene();
    QCOMPARE(scene.value(QStringLiteral("name")).toString(), QStringLiteral("Oráculo largo"));
    QCOMPARE(scene.value(QStringLiteral("width")).toInt(), 3840);
    QCOMPARE(scene.value(QStringLiteral("height")).toInt(), 2160);
    QCOMPARE(scene.value(QStringLiteral("defaultLayer")).toInt(), 7);
    QCOMPARE(rig.find<QLabel>("editorTitle")->text(), QStringLiteral("Oráculo largo  ·  por gravar"));
    QCOMPARE(refusal(scene), QString());
    // Uma cena sem nome não: volta o que estava.
    rig.type("sceneNameEdit", QStringLiteral("   "));
    QCOMPARE(rig.document()->scene().value(QStringLiteral("name")).toString(), QStringLiteral("Oráculo largo"));
    QCOMPARE(rig.find<QLineEdit>("sceneNameEdit")->text(), QStringLiteral("Oráculo largo"));
  }

  void seOMotorRecusarORascunhoOMotivoApareceJuntoAoPalco() {
    EditorRig rig;
    rig.open();
    rig.document()->select(QStringLiteral("nome"));
    QSignalSpy failed(&rig.client, &EngineClient::requestFailed);
    rig.fake.failNextWith(422, R"({"error":"nodes[1].fontFamily: falta o nome da fonte"})");
    rig.find<QDoubleSpinBox>("fontSizeSpin")->setValue(80);
    QTRY_COMPARE(rig.find<QLabel>("editorStatus")->text(), QStringLiteral("nodes[1].fontFamily: falta o nome da fonte"));
    QCOMPARE(failed.size(), 0);  // é do dia a dia de quem edita: não vai para a barra de avisos
    rig.find<QDoubleSpinBox>("fontSizeSpin")->setValue(64);
    QTRY_COMPARE(rig.find<QLabel>("editorStatus")->text(), QString());
  }

  void verAEntradaPassaAAnimacaoEVoltaAPermanencia() {
    EditorRig rig;
    rig.open();
    rig.document()->setAnimation(QStringLiteral("*"), QStringLiteral("in"), choice("fade", 0.2));
    rig.settle();
    rig.fake.clearPosts();
    rig.button("playInButton")->click();
    QTRY_VERIFY(!rig.shows().isEmpty() && rig.shows().first().value(QStringLiteral("segment")).toString() == QLatin1String("in"));
    QTRY_VERIFY_WITH_TIMEOUT(rig.shows().last().value(QStringLiteral("segment")).toString() == QLatin1String("hold"), 3000);
    double last = -1;
    int during = 0;
    for (const QJsonObject& show : rig.shows()) {
      if (show.value(QStringLiteral("segment")).toString() != QLatin1String("in")) continue;
      const double t = show.value(QStringLiteral("t")).toDouble(-1);
      QVERIFY(t >= last && t <= 0.2 + 1e-9);  // o tempo anda para a frente e não passa do fim
      last = t;
      during++;
    }
    QVERIFY(during >= 1);
    // Em permanência o palco fica parado: não seguem mais rascunhos.
    rig.settle();
    const qsizetype count = rig.shows().size();
    QTest::qWait(150);
    QCOMPARE(rig.shows().size(), count);
  }

  void mexerNaCenaAMeioDaAnimacaoParaA() {
    EditorRig rig;
    rig.open();
    rig.document()->setAnimation(QStringLiteral("*"), QStringLiteral("out"), choice("fade", 5.0));
    rig.settle();
    rig.button("playOutButton")->click();
    QTRY_VERIFY(rig.shows().last().value(QStringLiteral("segment")).toString() == QLatin1String("out"));
    rig.document()->setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 10);
    QTRY_VERIFY(rig.shows().last().value(QStringLiteral("segment")).toString() == QLatin1String("hold"));
    rig.settle();
    const qsizetype count = rig.shows().size();
    QTest::qWait(150);
    QCOMPARE(rig.shows().size(), count);
  }

  void juntarUmaImagemCopiaAParaAPastaDaCena() {
    EditorRig rig;
    rig.open();
    QTemporaryDir elsewhere;
    const QString path = elsewhere.filePath(QStringLiteral("Logo do clube.PNG"));
    QImage image(8, 4, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(path, "PNG"));

    QVERIFY(rig.page.addImageFile(path));
    const QString copied = rig.dir.filePath(QStringLiteral("cenas/oraculo/assets/Logo-do-clube.png"));
    QVERIFY(QFile::exists(copied));
    QCOMPARE(rig.node("imagem1").value(QStringLiteral("file")).toString(), QStringLiteral("assets/Logo-do-clube.png"));
    QCOMPARE(rig.document()->selected(), QStringLiteral("imagem1"));
    QCOMPARE(refusal(rig.document()->scene()), QString());

    // A mesma imagem outra vez serve-se do ficheiro que já lá está.
    QVERIFY(rig.page.addImageFile(path));
    QCOMPARE(rig.node("imagem2").value(QStringLiteral("file")).toString(), QStringLiteral("assets/Logo-do-clube.png"));
    // Outra imagem com o mesmo nome não escreve por cima da primeira.
    image.fill(Qt::blue);
    QVERIFY(image.save(path, "PNG"));
    QVERIFY(rig.page.addImageFile(path));
    QCOMPARE(rig.node("imagem3").value(QStringLiteral("file")).toString(), QStringLiteral("assets/Logo-do-clube-2.png"));
    QVERIFY(QFile::exists(rig.dir.filePath(QStringLiteral("cenas/oraculo/assets/Logo-do-clube-2.png"))));

    QVERIFY(!rig.page.addImageFile(elsewhere.filePath(QStringLiteral("nao-existe.png"))));
    QCOMPARE(rig.notices.size(), 1);
    QCOMPARE(rig.document()->nodes().size(), 6);
  }

  void juntarUmVideoHapCopiaAParaMediaDaCena() {
    EditorRig rig;
    rig.open();
    const QString source = QStringLiteral(SMARTCG_CORE_DATA "/hap_alpha_snappy.mov");
    QVERIFY(rig.page.addVideoFile(source));
    QVERIFY(QFile::exists(rig.dir.filePath(QStringLiteral("cenas/oraculo/media/hap_alpha_snappy.mov"))));
    const QJsonObject node = rig.node("video1");
    QCOMPARE(node.value(QStringLiteral("kind")).toString(), QStringLiteral("video"));
    QCOMPARE(node.value(QStringLiteral("file")).toString(), QStringLiteral("media/hap_alpha_snappy.mov"));
    QCOMPARE(rig.document()->selected(), QStringLiteral("video1"));
    QCOMPARE(refusal(rig.document()->scene()), QString());
    QVERIFY(!rig.page.importing());
    // Um HAP não precisa do motor.
    QVERIFY(rig.fake.posts(QStringLiteral("/api/media")).isEmpty());
  }

  void juntarUmaSequenciaDeImagensCopiaAPastaInteira() {
    EditorRig rig;
    rig.open();
    QTemporaryDir elsewhere;
    QDir().mkpath(elsewhere.filePath(QStringLiteral("Fumo animado")));
    for (int i = 0; i < 3; i++) {
      QImage image(4, 4, QImage::Format_ARGB32);
      image.fill(QColor(10 * i, 0, 0, 255));
      QVERIFY(image.save(elsewhere.filePath(QStringLiteral("Fumo animado/f_%1.png").arg(i, 3, 10, QLatin1Char('0'))), "PNG"));
    }
    QVERIFY(rig.page.addVideoFile(elsewhere.filePath(QStringLiteral("Fumo animado/f_000.png"))));
    const QString folder = rig.dir.filePath(QStringLiteral("cenas/oraculo/media/Fumo-animado"));
    QCOMPARE(QDir(folder).entryList(QDir::Files).size(), 3);
    QCOMPARE(rig.node("video1").value(QStringLiteral("file")).toString(), QStringLiteral("media/Fumo-animado"));
    // A mesma sequência outra vez serve-se da pasta que já lá está.
    QVERIFY(rig.page.addVideoFile(elsewhere.filePath(QStringLiteral("Fumo animado/f_000.png"))));
    QCOMPARE(rig.node("video2").value(QStringLiteral("file")).toString(), QStringLiteral("media/Fumo-animado"));
  }

  void umVideoProResEConvertidoPeloMotorEJuntaSeNoFim() {
    EditorRig rig;
    rig.open();
    const qsizetype before = rig.document()->nodes().size();
    QVERIFY(rig.page.addVideoFile(QStringLiteral(SMARTCG_CORE_DATA "/prores.mov")));
    QTRY_VERIFY(!rig.fake.posts(QStringLiteral("/api/media")).isEmpty());
    const QJsonObject post = rig.fake.posts(QStringLiteral("/api/media")).first();
    QCOMPARE(post.value(QStringLiteral("scene")).toString(), QStringLiteral("oraculo"));
    QVERIFY(post.value(QStringLiteral("file")).toString().endsWith(QStringLiteral("prores.mov")));
    QVERIFY(rig.page.importing());
    QCOMPARE(rig.document()->nodes().size(), before);  // ainda não: a conversão não acabou
    // Segundo pedido enquanto o primeiro corre: recusado.
    rig.notices.clear();
    QVERIFY(!rig.page.addVideoFile(QStringLiteral(SMARTCG_CORE_DATA "/prores.mov")));
    QCOMPARE(rig.notices.size(), 1);
    // A conversão acaba: o elemento junta-se.
    rig.fake.setMedia(R"({"ffmpeg":true,"jobs":[{"id":1,"scene":"oraculo","input":"x","state":"pronto","output":"media/prores.mov","message":""}]})");
    QTRY_COMPARE(rig.document()->nodes().size(), before + 1);
    QCOMPARE(rig.node("video1").value(QStringLiteral("file")).toString(), QStringLiteral("media/prores.mov"));
    QVERIFY(!rig.page.importing());
  }

  void umaConversaoQueFalhaNaoJuntaNada() {
    EditorRig rig;
    rig.open();
    const qsizetype before = rig.document()->nodes().size();
    QVERIFY(rig.page.addVideoFile(QStringLiteral(SMARTCG_CORE_DATA "/prores.mov")));
    QTRY_VERIFY(rig.page.importing());
    rig.notices.clear();
    rig.fake.setMedia(R"({"ffmpeg":true,"jobs":[{"id":1,"scene":"oraculo","input":"x","state":"falhou","output":"","message":"O ffmpeg não conseguiu converter"}]})");
    QTRY_VERIFY(!rig.page.importing());
    QCOMPARE(rig.document()->nodes().size(), before);
    QVERIFY(!rig.notices.isEmpty());
    QVERIFY(rig.notices.last().contains(QStringLiteral("ffmpeg")));
  }

  void asPropriedadesDeUmVideoGravamLoopFimECadencia() {
    EditorRig rig;
    rig.open();
    QVERIFY(rig.page.addVideoFile(QStringLiteral(SMARTCG_CORE_DATA "/hap_dxt1.mov")));
    auto* loop = rig.page.findChild<QCheckBox*>(QStringLiteral("loopCheck"));
    auto* end = rig.page.findChild<QComboBox*>(QStringLiteral("endCombo"));
    auto* fps = rig.page.findChild<QDoubleSpinBox*>(QStringLiteral("fpsSpin"));
    QVERIFY(loop && end && fps);
    QVERIFY(loop->isVisibleTo(&rig.page));
    QVERIFY(end->isVisibleTo(&rig.page));
    QVERIFY(!fps->isVisibleTo(&rig.page));  // um .mov traz a sua cadência
    loop->click();
    QCOMPARE(rig.node("video1").value(QStringLiteral("loop")).toBool(), true);
    end->setCurrentIndex(1);
    Q_EMIT end->activated(1);
    QCOMPARE(rig.node("video1").value(QStringLiteral("end")).toString(), QStringLiteral("hide"));
    QCOMPARE(refusal(rig.document()->scene()), QString());
    // Uma barra não mostra nada disto.
    rig.document()->select(QStringLiteral("barra"));
    QVERIFY(!loop->isVisibleTo(&rig.page));
    QVERIFY(!end->isVisibleTo(&rig.page));
  }

  void oBotaoDeVideoPerguntaPeloFicheiro() {
    EditorRig rig;
    rig.open();
    rig.page.askVideoFile = [] { return QStringLiteral(SMARTCG_CORE_DATA "/hap_dxt1.mov"); };
    rig.button("addVideoButton")->click();
    QCOMPARE(rig.node("video1").value(QStringLiteral("file")).toString(), QStringLiteral("media/hap_dxt1.mov"));
    rig.page.askVideoFile = [] { return QString(); };
    rig.button("addVideoButton")->click();
    QVERIFY(rig.document()->node(QStringLiteral("video2")).isEmpty());
  }

  void oBotaoDeImagemPerguntaPeloFicheiro() {
    EditorRig rig;
    rig.open();
    QTemporaryDir elsewhere;
    const QString path = elsewhere.filePath(QStringLiteral("fundo.png"));
    QImage image(4, 4, QImage::Format_ARGB32);
    image.fill(Qt::green);
    QVERIFY(image.save(path, "PNG"));
    rig.page.askImageFile = [path] { return path; };
    rig.button("addImageButton")->click();
    QCOMPARE(rig.node("imagem1").value(QStringLiteral("file")).toString(), QStringLiteral("assets/fundo.png"));
    rig.page.askImageFile = [] { return QString(); };  // cancelou
    rig.button("addImageButton")->click();
    QCOMPARE(rig.document()->nodes().size(), 4);
  }

  void fecharOStudioComAlteracoesPorGravarPergunta() {
    EditorRig rig;
    rig.open();
    QVERIFY(rig.page.confirmClose());  // nada por gravar: fecha sem perguntar
    QVERIFY(rig.asked.isEmpty());

    rig.document()->setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 300);
    rig.settle();
    rig.fake.clearPosts();
    rig.answer = EditorPage::Unsaved::Cancel;
    QVERIFY(!rig.page.confirmClose());
    rig.answer = EditorPage::Unsaved::Discard;
    QVERIFY(rig.page.confirmClose());
    QVERIFY(rig.sceneCommands().isEmpty());
    rig.answer = EditorPage::Unsaved::Save;
    QVERIFY(rig.page.confirmClose());  // espera pela resposta do motor
    QCOMPARE(rig.sceneCommands(), QStringList{QStringLiteral("save")});
    QVERIFY(!rig.page.hasUnsavedChanges());
  }

  void seGravarFalharAoFecharNaoFecha() {
    EditorRig rig;
    rig.open();
    rig.document()->setNodeValue(QStringLiteral("barra"), QStringLiteral("x"), 300);
    rig.settle();
    rig.answer = EditorPage::Unsaved::Save;
    rig.fake.failNextWith(422, R"({"error":"a cena tem erros"})");
    QVERIFY(!rig.page.confirmClose());
    QVERIFY(rig.page.hasUnsavedChanges());
  }

  void fecharAPaginaAMeioDeEscreverNaoRebenta() {
    QTemporaryDir dir;
    FakeEngine fake;
    fake.setScenes(kEditorScenes);
    fake.setSceneText(QStringLiteral("oraculo"), sceneText(QStringLiteral("oraculo"), QStringLiteral("Oráculo")));
    fake.setEditorReply(kBoxes);
    EngineClient client(fake.port());
    auto* page = new EditorPage(&client, dir.path());
    page->resize(1500, 900);
    page->show();
    page->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(page));
    QTRY_VERIFY(client.connected());
    page->openScene(QStringLiteral("oraculo"));
    QTRY_VERIFY(page->document()->isOpen());
    page->document()->select(QStringLiteral("nome"));
    auto* text = page->findChild<QLineEdit*>(QStringLiteral("textEdit"));
    text->setFocus();
    QTRY_VERIFY(text->hasFocus());
    QTest::keyClicks(text, QStringLiteral(" Maria"));
    delete page;  // o campo perde o foco ao ser destruído e avisa que acabou de ser escrito
    QCoreApplication::processEvents();
    QTRY_VERIFY(client.pendingCommands() == 0 && client.editorIdle());  // as respostas que ainda chegam já não têm página
  }

  void semMotorOPalcoAvisa() {
    QTemporaryDir dir;
    EngineClient client(1);  // ninguém à escuta
    EditorPage page(&client, dir.path());
    page.show();
    QCOMPARE(page.findChild<StageView*>(QStringLiteral("stage"))->message(), QStringLiteral("À espera do motor"));
    QVERIFY(!page.findChild<QPushButton*>(QStringLiteral("saveButton"))->isEnabled());
  }
};

class EngineClientEditorTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void deVariosRascunhosSeguidosSoContaOUltimo() {
    FakeEngine fake;
    EngineClient client(fake.port());
    QTRY_VERIFY(client.connected());
    QList<int> answered;
    for (int n = 1; n <= 4; n++) client.editorShow(QJsonObject{{"command", "show"}, {"n", n}}, [&answered, n](const QJsonObject&) { answered.append(n); });
    QVERIFY(!client.editorIdle());
    QTRY_VERIFY(client.editorIdle());
    // O primeiro seguiu logo; enquanto o motor respondia chegaram três, e só o último interessava.
    QCOMPARE(answered, (QList<int>{1, 4}));
    const QList<QJsonObject> posts = fake.posts(QStringLiteral("/api/editor"));
    QCOMPARE(posts.size(), 2);
    QCOMPARE(posts.last().value(QStringLiteral("n")).toInt(), 4);
  }

  void umRascunhoRecusadoDaOMotivoAQuemPediu() {
    FakeEngine fake;
    EngineClient client(fake.port());
    QTRY_VERIFY(client.connected());
    QSignalSpy failed(&client, &EngineClient::requestFailed);
    QString reason;
    bool done = false;
    // (Sem aspas dentro do texto: o moc do Qt perde-se numa cadeia R"(…)" que tenha \" lá dentro.)
    fake.failNextWith(422, R"({"error":"nodes[0].kind: não conheço este tipo"})");
    client.editorShow(QJsonObject{{"command", "show"}}, [&done](const QJsonObject&) { done = true; }, [&reason](const QString& why) { reason = why; });
    QTRY_VERIFY(!reason.isEmpty());
    QCOMPARE(reason, QStringLiteral("nodes[0].kind: não conheço este tipo"));
    QVERIFY(!done);
    QCOMPARE(failed.size(), 0);
    // O seguinte já passa.
    client.editorShow(QJsonObject{{"command", "show"}}, [&done](const QJsonObject&) { done = true; });
    QTRY_VERIFY(done);
  }

  void lerUmaCenaEPedirUmaQueNaoExiste() {
    FakeEngine fake;
    fake.setSceneText(QStringLiteral("oraculo"), sceneText(QStringLiteral("oraculo"), QStringLiteral("Oráculo")));
    EngineClient client(fake.port());
    QTRY_VERIFY(client.connected());
    QJsonObject scene;
    client.requestScene(QStringLiteral("oraculo"), [&scene](const QJsonObject& reply) { scene = reply; });
    QTRY_COMPARE(scene.value(QStringLiteral("name")).toString(), QStringLiteral("Oráculo"));
    QSignalSpy failed(&client, &EngineClient::requestFailed);
    bool answered = false;
    client.requestScene(QStringLiteral("fantasma"), [&answered](const QJsonObject&) { answered = true; });
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0][0].toString(), QStringLiteral("essa cena não existe"));
    QVERIFY(!answered);
  }

  void osPedidosAsCenasVaoNaFilaPelaOrdem() {
    FakeEngine fake;
    EngineClient client(fake.port());
    QTRY_VERIFY(client.connected());
    QStringList order;
    client.sceneCommand(QJsonObject{{"command", "save"}, {"id", "a"}}, [&order](const QJsonObject&) { order.append(QStringLiteral("save")); });
    client.sceneCommand(QJsonObject{{"command", "duplicate"}, {"id", "a"}}, [&order](const QJsonObject& reply) { order.append(reply.value(QStringLiteral("id")).toString()); });
    QTRY_COMPARE(order, (QStringList{QStringLiteral("save"), QStringLiteral("nova")}));
    QCOMPARE(fake.posts(QStringLiteral("/api/scenes")).size(), 2);
  }
};

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  int failed = 0;
  failed += runTests<AnimationPresetsTest>(argc, argv);
  failed += runTests<SceneDocumentTest>(argc, argv);
  failed += runTests<StageViewTest>(argc, argv);
  failed += runTests<EditorPageTest>(argc, argv);
  failed += runTests<EngineClientEditorTest>(argc, argv);
  return failed;
}

#include "editor_test.moc"
