// smartcg: o Studio do Smart CG Pro, a janela do operador.
//
//   smartcg.exe [--workspace <pasta>] [--port <n>] [--screenshot <ficheiro.png> [--page operar|editor|saidas|sistema|presets] [--scene <id>]]

#include <QApplication>
#include <QElapsedTimer>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QListWidget>

#include "editor_page.h"
#include "engine_client.h"
#include "engine_launcher.h"
#include "main_window.h"
#include "preset_dialog.h"
#include "theme.h"

namespace {

QString option(const QStringList& args, const QString& name) {
  const qsizetype index = args.indexOf(name);
  return index >= 0 && index + 1 < args.size() ? args[index + 1] : QString();
}

// Processa eventos até a condição ser verdadeira ou o tempo acabar.
template <class Condition>
bool waitFor(Condition&& condition, int milliseconds) {
  QElapsedTimer timer;
  timer.start();
  while (!condition()) {
    if (timer.elapsed() > milliseconds) return false;
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  QApplication::setApplicationName(QStringLiteral("Smart CG Pro"));
  QApplication::setWindowIcon(QIcon(QStringLiteral(":/logo.png")));
  theme::apply(app);

  const QStringList args = QApplication::arguments();
  const QString screenshot = option(args, QStringLiteral("--screenshot"));
  QString workspace = option(args, QStringLiteral("--workspace"));
  if (workspace.isEmpty()) workspace = EngineLauncher::defaultWorkspace();
  bool portOk = false;
  int port = option(args, QStringLiteral("--port")).toInt(&portOk);
  if (!portOk || port < 1 || port > 65534) port = 5700;

  EngineLauncher::prepareWorkspace(workspace);
  EngineLauncher launcher(workspace, port);
  const bool running = launcher.ensureRunning();

  EngineClient client(port);
  MainWindow window(&client, workspace);
  if (!screenshot.isEmpty()) {
    // A captura não tira o foco a quem está a trabalhar, nem reage ao teclado ou ao rato dessa pessoa.
    window.setAttribute(Qt::WA_ShowWithoutActivating);
    window.setAttribute(Qt::WA_TransparentForMouseEvents);
    window.setWindowFlag(Qt::WindowDoesNotAcceptFocus);
  }
  window.show();
  if (!running) window.showNotice(launcher.error());

  if (!screenshot.isEmpty()) {
    // Para verificar o aspeto: espera pelo motor, grava a janela e sai.
    window.setShutdownOnClose(false);
    window.showPage(option(args, QStringLiteral("--page")));
    const bool connected = waitFor([&] { return !client.state().isEmpty(); }, 15000);
    // Para a página do editor: abre esta cena e escolhe o primeiro elemento, para se ver a seleção e as propriedades.
    const QString scene = option(args, QStringLiteral("--scene"));
    if (connected && !scene.isEmpty()) {
      window.editor()->openScene(scene);
      waitFor([&] { return window.editor()->document()->isOpen(); }, 3000);
      const QJsonArray nodes = window.editor()->document()->nodes();
      if (!nodes.isEmpty()) window.editor()->document()->select(nodes.last().toObject().value(QStringLiteral("id")).toString());
    }
    waitFor([] { return false; }, 1200);  // tempo para as listas e o monitor de Programa chegarem
    bool saved = false;
    if (option(args, QStringLiteral("--page")) == QLatin1String("presets")) {
      // A janela "Nova cena" do Editor, com os presets do motor e os oráculos escolhidos.
      QJsonArray presets;
      bool received = false;
      client.requestPresets([&](const QJsonObject& reply) {
        presets = reply.value(QStringLiteral("presets")).toArray();
        received = true;
      });
      waitFor([&] { return received; }, 5000);
      PresetDialog dialog(presets);
      dialog.setAttribute(Qt::WA_ShowWithoutActivating);
      dialog.show();
      if (auto* categories = dialog.findChild<QListWidget*>(QStringLiteral("categoryList")))
        for (int row = 0; row < categories->count(); row++)
          if (categories->item(row)->text() == QStringLiteral("Oráculos")) categories->setCurrentRow(row);
      if (auto* list = dialog.findChild<QListWidget*>(QStringLiteral("presetList"))) list->setCurrentRow(0);
      waitFor([] { return false; }, 600);
      saved = received && dialog.grab().save(screenshot, "PNG");
    } else {
      saved = window.grab().save(screenshot, "PNG");
    }
    if (launcher.launched()) {
      client.shutdown();
      waitFor([&] { return !client.connected(); }, 2000);
    }
    return connected && saved ? 0 : 1;
  }
  return QApplication::exec();
}
