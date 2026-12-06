#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSignalSpy>
#include <QtTest>

#include <smartcg/core/scene_json.h>

#include "animation_presets.h"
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
    QCOMPARE(clicked[0][0].toString(), QStringLiteral("barra"));
    QCOMPARE(moved.last()[0].toString(), QStringLiteral("barra"));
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

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  int failed = 0;
  { AnimationPresetsTest test; failed += QTest::qExec(&test, argc, argv); }
  { SceneDocumentTest test; failed += QTest::qExec(&test, argc, argv); }
  { StageViewTest test; failed += QTest::qExec(&test, argc, argv); }
  return failed;
}

#include "editor_test.moc"
