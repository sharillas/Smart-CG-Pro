#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QtTest>

#include "preset_dialog.h"
#include "preset_preview.h"
#include "theme.h"

namespace {

QJsonObject sceneWith(const QJsonArray& nodes) {
  return {{"format", "smartcg.scene"}, {"version", 1}, {"id", "t"}, {"name", "T"}, {"width", 1920}, {"height", 1080}, {"nodes", nodes}};
}
QJsonObject rect(double x, double y, double w, double h, const QString& fill, double opacity = 1) {
  return {{"id", "r"}, {"kind", "rect"}, {"x", x}, {"y", y}, {"width", w}, {"height", h}, {"fill", fill}, {"opacity", opacity}};
}
QRgb at(const QImage& image, int x, int y) { return image.pixel(x, y); }

QJsonObject preset(const QString& id, const QString& name, const QString& category, const QString& description, bool user = false) {
  return {{"id", id}, {"name", name}, {"category", category}, {"description", description}, {"width", 1920}, {"height", 1080}, {"user", user},
          {"fields", QJsonArray()}, {"scene", sceneWith({rect(0, 800, 1200, 200, "#12355B")})}};
}
QJsonArray samplePresets() {
  return {preset("biblioteca/barra", "Barra", "Oráculos", "Uma barra."), preset("biblioteca/faixa", "Faixa", "Oráculos", "Uma faixa."),
          preset("biblioteca/marcador", "Marcador", "Marcadores", "Um marcador."), preset("meus/meu", "O meu", "Os meus presets", "", true)};
}

}  // namespace

class PresetTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void initTestCase() { theme::apply(*qApp); }

  void aMiniaturaPintaOsRetangulosNoSitioCerto() {
    const QImage image = presetPreview(sceneWith({rect(960, 0, 960, 1080, "#FF0000")}), QSize(320, 180));
    QCOMPARE(image.size(), QSize(320, 180));
    QCOMPARE(at(image, 240, 90), qRgb(255, 0, 0));
    QVERIFY(at(image, 80, 90) != qRgb(255, 0, 0));
  }

  void aCorComOitoDigitosTemOAlfaNoFim() {
    const QImage empty = presetPreview(sceneWith({}), QSize(320, 180));
    const QImage clear = presetPreview(sceneWith({rect(0, 0, 1920, 1080, "#00FF0000")}), QSize(320, 180));  // alfa 00: invisível
    QCOMPARE(at(clear, 160, 90), at(empty, 160, 90));
    const QImage half = presetPreview(sceneWith({rect(0, 0, 1920, 1080, "#00FF0080")}), QSize(320, 180));  // verde a meio
    QVERIFY(qGreen(at(half, 160, 90)) > qGreen(at(empty, 160, 90)) + 40);
    QVERIFY(qGreen(at(half, 160, 90)) < 250);
  }

  void aOpacidadeEOsElementosEscondidosContam() {
    const QImage empty = presetPreview(sceneWith({}), QSize(320, 180));
    QJsonObject hidden = rect(0, 0, 1920, 1080, "#FF0000");
    hidden.insert("visible", false);
    QCOMPARE(at(presetPreview(sceneWith({hidden}), QSize(320, 180)), 160, 90), at(empty, 160, 90));
    const QRgb half = at(presetPreview(sceneWith({rect(0, 0, 1920, 1080, "#FF0000", 0.5)}), QSize(320, 180)), 160, 90);
    QVERIFY(qRed(half) > qRed(at(empty, 160, 90)));
    QVERIFY(qRed(half) < 255);
  }

  void aElipseNaoPintaOsCantos() {
    const QJsonObject ellipse{{"id", "e"}, {"kind", "ellipse"}, {"x", 0}, {"y", 0}, {"width", 1920}, {"height", 1080}, {"fill", "#0000FF"}};
    const QImage image = presetPreview(sceneWith({ellipse}), QSize(320, 180));
    QCOMPARE(at(image, 160, 90), qRgb(0, 0, 255));
    QVERIFY(at(image, 1, 1) != qRgb(0, 0, 255));
  }

  void todosOsPresetsDaBibliotecaTemDesenho() {
    const QDir library(QStringLiteral(SMARTCG_BIBLIOTECA));
    const QStringList folders = library.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QVERIFY(folders.size() >= 16);
    for (const QString& folder : folders) {
      QFile file(library.filePath(folder + QStringLiteral("/scene.json")));
      QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(folder));
      const QJsonObject scene = QJsonDocument::fromJson(file.readAll()).object();
      const QImage image = presetPreview(scene, QSize(256, 144));
      QCOMPARE(image.size(), QSize(256, 144));
      QVERIFY2(image != presetPreview(sceneWith({}), QSize(256, 144)), qPrintable(folder));  // alguma coisa foi desenhada sobre o fundo
    }
  }

  void oDialogoAgrupaPorCategoria() {
    PresetDialog dialog(samplePresets());
    auto* categories = dialog.findChild<QListWidget*>(QStringLiteral("categoryList"));
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("presetList"));
    QVERIFY(categories && list);
    QCOMPARE(categories->count(), 4);  // Todos e as categorias, pela ordem em que o motor as envia, sem repetir
    QCOMPARE(categories->item(0)->text(), QStringLiteral("Todos"));
    QCOMPARE(categories->item(1)->text(), QStringLiteral("Oráculos"));
    QCOMPARE(categories->item(2)->text(), QStringLiteral("Marcadores"));
    QCOMPARE(categories->item(3)->text(), QStringLiteral("Os meus presets"));
    QCOMPARE(list->count(), 5);  // a cena em branco e os quatro presets
    QCOMPARE(list->item(0)->text(), QStringLiteral("Cena em branco"));
    categories->setCurrentRow(1);
    QCOMPARE(list->count(), 2);
    QCOMPARE(list->item(0)->text(), QStringLiteral("Barra"));
    categories->setCurrentRow(3);
    QCOMPARE(list->count(), 1);
    QCOMPARE(list->item(0)->text(), QStringLiteral("O meu"));
  }

  void escolherUmPresetPreencheONomeEADescricao() {
    PresetDialog dialog(samplePresets());
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("presetList"));
    auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("sceneName"));
    auto* create = dialog.findChild<QPushButton*>(QStringLiteral("createSceneButton"));
    auto* description = dialog.findChild<QLabel*>(QStringLiteral("presetDescription"));
    QVERIFY(name && create && description);
    list->setCurrentRow(2);  // Faixa
    QCOMPARE(name->text(), QStringLiteral("Faixa"));
    QCOMPARE(description->text(), QStringLiteral("Uma faixa."));
    QVERIFY(create->isEnabled());
    name->setText(QStringLiteral("Oráculo do jogo"));
    list->setCurrentRow(1);  // outro preset: o que o utilizador escreveu não se perde
    QCOMPARE(name->text(), QStringLiteral("Oráculo do jogo"));
    dialog.findChild<QPushButton*>(QStringLiteral("createSceneButton"))->click();
    QCOMPARE(dialog.presetId(), QStringLiteral("biblioteca/barra"));
    QCOMPARE(dialog.sceneName(), QStringLiteral("Oráculo do jogo"));
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
  }

  void aCenaEmBrancoPedeUmNome() {
    PresetDialog dialog(samplePresets());
    auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("sceneName"));
    auto* create = dialog.findChild<QPushButton*>(QStringLiteral("createSceneButton"));
    QVERIFY(!create->isEnabled());  // a cena em branco não tem nome por omissão
    name->setText(QStringLiteral("  Rodapé  "));
    QVERIFY(create->isEnabled());
    create->click();
    QCOMPARE(dialog.presetId(), QString());
    QCOMPARE(dialog.sceneName(), QStringLiteral("Rodapé"));
  }

  void umPresetNoutraCategoriaMantemOId() {
    PresetDialog dialog(samplePresets());
    auto* categories = dialog.findChild<QListWidget*>(QStringLiteral("categoryList"));
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("presetList"));
    categories->setCurrentRow(3);
    list->setCurrentRow(0);
    dialog.findChild<QPushButton*>(QStringLiteral("createSceneButton"))->click();
    QCOMPARE(dialog.presetId(), QStringLiteral("meus/meu"));
  }

  void duploCliqueNumPresetCria() {
    PresetDialog dialog(samplePresets());
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("presetList"));
    QSignalSpy accepted(&dialog, &QDialog::accepted);
    Q_EMIT list->itemDoubleClicked(list->item(3));  // Marcador
    QCOMPARE(accepted.count(), 1);
    QCOMPARE(dialog.presetId(), QStringLiteral("biblioteca/marcador"));
    QCOMPARE(dialog.sceneName(), QStringLiteral("Marcador"));
  }

  void semPresetsSoHaACenaEmBranco() {
    PresetDialog dialog(QJsonArray{});
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("presetList"));
    QCOMPARE(list->count(), 1);
    QCOMPARE(dialog.findChild<QListWidget*>(QStringLiteral("categoryList"))->count(), 1);
  }
};

QTEST_MAIN(PresetTest)
#include "preset_test.moc"
