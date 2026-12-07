#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QtTest>

#include "editor_page.h"
#include "fake_engine.h"
#include "main_window.h"
#include "theme.h"

namespace {

const char* const kNames[] = {"navOperar", "navEditor", "navSaidas", "navSistema"};
const char* const kTitles[] = {"Operar", "Editor", "Saídas", "Sistema"};

struct WindowRig {
  FakeEngine fake;
  QTemporaryDir dir;
  EngineClient client;
  MainWindow window;

  WindowRig() : client(fake.port()), window(&client, dir.path()) {
    window.resize(1400, 860);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
  }
  QPushButton* nav(const char* name) { return window.findChild<QPushButton*>(QString::fromLatin1(name)); }
  bool current(int i) {
    QPushButton* button = nav(kNames[i]);
    return button && button->property("current").toBool();
  }
  QWidget* sidebar() { return window.findChild<QWidget*>(QStringLiteral("sidebar")); }
};

}  // namespace

class MainWindowTest : public QObject {
  Q_OBJECT
 private Q_SLOTS:
  void initTestCase() { theme::apply(*qApp); }  // com o aspeto verdadeiro: é por ele que se medem as larguras

  void aBarraLateralEUmaFaixaDeIconesComDicas() {
    WindowRig rig;
    QVERIFY(rig.sidebar());
    QVERIFY2(rig.sidebar()->width() <= 72, qPrintable(QStringLiteral("a faixa tem %1 px").arg(rig.sidebar()->width())));
    for (int i = 0; i < 4; i++) {
      QPushButton* button = rig.nav(kNames[i]);
      QVERIFY2(button, kNames[i]);
      QVERIFY(button->text().isEmpty());                                       // só o ícone
      QVERIFY(!button->icon().isNull());
      QVERIFY(button->toolTip().contains(QString::fromUtf8(kTitles[i])));      // diz o que é ao passar o rato
      QCOMPARE(button->accessibleName(), QString::fromUtf8(kTitles[i]));       // e um leitor de ecrã também o lê
      QVERIFY(button->width() <= 56);
      QVERIFY(button->toolTip().contains(QStringLiteral("Ctrl+%1").arg(i + 1)));
    }
  }

  void aPaginaAtualFicaMarcadaEOsAtalhosMudamDePagina() {
    WindowRig rig;
    QVERIFY(rig.current(0));
    rig.window.showPage(QStringLiteral("saidas"));
    for (int i = 0; i < 4; i++) QCOMPARE(rig.current(i), i == 2);
    rig.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&rig.window));
    QTest::keyClick(&rig.window, Qt::Key_2, Qt::ControlModifier);
    for (int i = 0; i < 4; i++) QCOMPARE(rig.current(i), i == 1);
    QVERIFY(rig.nav("navSistema"));
    rig.nav("navSistema")->click();
    for (int i = 0; i < 4; i++) QCOMPARE(rig.current(i), i == 3);
  }

  void oEditorComTrabalhoPorGravarFicaAssinalado() {
    WindowRig rig;
    QPushButton* editor = rig.nav("navEditor");
    QVERIFY(editor);
    const qint64 before = editor->icon().cacheKey();
    const QString plain = editor->toolTip();
    QVERIFY(!plain.contains(QStringLiteral("por gravar")));
    Q_EMIT rig.window.editor()->unsavedChanged(true);
    QVERIFY(editor->toolTip().contains(QStringLiteral("por gravar")));
    QVERIFY(editor->icon().cacheKey() != before);                              // o ícone ganha uma bolinha
    Q_EMIT rig.window.editor()->unsavedChanged(false);
    QCOMPARE(editor->toolTip(), plain);
  }

  void oEstadoDoMotorCabeNaFaixa() {
    WindowRig rig;
    auto* text = rig.window.findChild<QLabel*>(QStringLiteral("engineText"));
    auto* dot = rig.window.findChild<QLabel*>(QStringLiteral("engineDot"));
    QVERIFY(text && dot);
    QTRY_VERIFY(rig.client.connected());
    QTRY_VERIFY(!text->text().contains(QStringLiteral("desligado")));
    QVERIFY(dot->toolTip().contains(QStringLiteral("Motor")));
    QVERIFY2(text->sizeHint().width() <= rig.sidebar()->width(), qPrintable(QStringLiteral("«%1» pede %2 px numa faixa de %3").arg(text->text()).arg(text->sizeHint().width()).arg(rig.sidebar()->width())));
  }
};

QTEST_MAIN(MainWindowTest)
#include "main_window_test.moc"
