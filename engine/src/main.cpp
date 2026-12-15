// smartcg-engine: o motor do Smart CG Pro. Sem janela; comandado pela API (docs/API.md).

#include <smartcg/core/journal.h>
#include <smartcg/core/restart_policy.h>
#include <smartcg/core/stall_detector.h>
#include <smartcg/core/version.h>
#include <smartcg/outputs/display_output.h>
#include <smartcg/outputs/null_output.h>
#include <smartcg/outputs/sdi.h>
#include <smartcg/render/image_loader.h>
#include <smartcg/render/strings.h>

#include <objbase.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTimer>

#include <cstdio>
#include <fstream>
#include <sstream>

#include "control_server.h"
#include "data_service.h"
#include "engine_config.h"
#include "frame_loop.h"
#include "journal_writer.h"
#include "input_service.h"
#include "links_service.h"
#include "mos_service.h"
#include "log.h"
#include "output_factory.h"
#include "outputs_manager.h"
#include "rundown_service.h"
#include "scene_library.h"

using namespace smartcg;

namespace {

constexpr int kExitFailure = 1;

// Volta a pôr no ar, já em permanência, o que o diário diz que estava no ar. Devolve as camadas que voltaram.
std::vector<JournalEntry> restoreFromJournal(const std::filesystem::path& journalFile, PlayoutDirector& director) {
  std::vector<JournalEntry> restored;
  std::ifstream in(journalFile, std::ios::binary);
  if (!in) return restored;
  std::ostringstream text;
  text << in.rdbuf();
  for (const JournalEntry& entry : parseJournal(text.str())) {
    const PlayoutResult result = director.restore(entry.layer, entry.scene, entry.fields);
    if (result.status == 200) {
      logLine("reposição: camada " + std::to_string(entry.layer) + " com \"" + entry.scene + "\"");
      restored.push_back(entry);
    } else {
      logLine("reposição: camada " + std::to_string(entry.layer) + " fica vazia: " + result.error);
    }
  }
  return restored;
}

// Escreve as placas SDI que se podem usar, uma por linha, ou porque é que não há nenhuma.
void listSdi() {
  const SdiDevices found = listSdiDevices();
  if (found.availability == SdiAvailability::NotBuilt) {
    std::puts("esta compilação não inclui suporte DeckLink");
    return;
  }
  if (found.availability == SdiAvailability::DriverMissing) {
    std::puts("o controlador Desktop Video da Blackmagic não está instalado");
    return;
  }
  if (found.devices.empty()) {
    std::puts("nenhuma placa DeckLink com keyer encontrada");
    return;
  }
  for (const SdiDeviceInfo& device : found.devices) {
    std::string line = std::to_string(device.index) + ": " + device.name + " [" + (device.externalKey ? "externo" : "") +
                       (device.externalKey && device.internalKey ? " " : "") + (device.internalKey ? "interno" : "") + "]";
    for (const std::string& format : device.formats) line += " " + format;
    std::puts(line.c_str());
  }
}

}  // namespace

int main(int argc, char** argv) {
  // Sem caixas de erro do Windows: se o motor rebentar, sai logo e a guarda relança-o.
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
  // As placas SDI falam por COM, a partir de fios sem apartamento próprio: este é um deles.
  const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  struct ComGuard {
    HRESULT hr;
    ~ComGuard() {
      if (SUCCEEDED(hr)) CoUninitialize();
    }
  } comGuard{com};
  QCoreApplication app(argc, argv);
  QCoreApplication::setApplicationName(QStringLiteral("Smart CG Pro"));
  QCoreApplication::setApplicationVersion(QStringLiteral(SMARTCG_VERSION));

  EngineConfig config;
  try {
    config = parseArgs(QCoreApplication::arguments().mid(1));
  } catch (const std::invalid_argument& e) {
    std::fprintf(stderr, "smartcg-engine: %s\n", e.what());
    return kExitConfig;
  }
  if (config.versionOnly) {
    std::puts(SMARTCG_VERSION);
    return kExitOk;
  }
  if (config.listSdiOnly) {
    listSdi();
    return kExitOk;
  }

  // Pasta de trabalho.
  std::error_code ec;
  for (const char* sub : {"cenas", "estado", "registos", "presets"}) {
    std::filesystem::create_directories(config.workspace / sub, ec);
    if (ec) {
      std::fprintf(stderr, "smartcg-engine: não consigo usar a pasta de trabalho \"%s\"\n", narrow(config.workspace.wstring()).c_str());
      return kExitConfig;
    }
  }
  openLog(config.workspace / "registos", "motor");
  logLine(std::string("Smart CG Pro ") + SMARTCG_VERSION + " a arrancar");

  // As portas primeiro: se já houver um motor nesta porta, sai logo, sem tocar na gráfica.
  ControlServer server;
  QString portError;
  if (!server.listen(config.port, &portError)) {
    logLine(portError.toStdString());
    return kExitConfig;
  }

  enableDpiAwareness();
  try {
    GpuDevice gpu = GpuDevice::create(config.warp);
    logLine("gráfica: " + narrow(gpu.adapterName()) + (config.warp ? " (render por software)" : ""));

    SceneLibrary library(config.workspace / "cenas");
    FrameLoop loop(gpu, config.width, config.height);
    PlayoutDirector director(gpu, library, loop);

    // Saídas: as da linha de comandos; senão as gravadas; senão só o relógio interno.
    const std::filesystem::path settingsFile = config.workspace / "definicoes.json";
    const auto specs = !config.outputs.empty() ? config.outputs : readSavedOutputs(settingsFile);
    OutputsManager outputs(gpu, loop, systemSdi());
    for (const std::string& problem : outputs.startWith(specs)) logLine("saída que não abriu: " + problem);
    for (const OutputInfo& output : loop.status().outputs) logLine("saída: " + output.name + " (" + output.content + ")");

    // O que estava no ar entra na fila antes do primeiro frame: volta sem animação de entrada.
    std::vector<JournalEntry> restored;
    if (config.restore) restored = restoreFromJournal(config.workspace / "estado" / "no-ar.json", director);

    loop.start();
    // O alinhamento aberto da última vez volta, na mesma posição, e as camadas repostas ficam ligadas aos seus itens.
    RundownService rundown(loop, library, director, config.workspace);
    // As fontes de dados leem-se antes de o alinhamento abrir, para o que volta ao ar já levar os valores.
    DataService data(config.workspace);
    rundown.desk().setData(&data.store());
    data.start();
    rundown.start(restored);
    data.setOnChange([&] {
      rundown.desk().dataChanged(rundown.now());
      rundown.saveSession();
    });
    // Os disparos de fora (OSC, RossTalk, tally) cumprem-se como um pedido a /api/rundown. Só abrem o que ligacoes.json pedir.
    LinksService links(config.workspace, [&](const std::string& action) -> std::string {
      try {
        rundown.desk().command(action, rundown.now());
        rundown.saveSession();
        return {};
      } catch (const RundownError& e) {
        return e.what();
      } catch (const std::exception& e) {
        logLine(std::string("erro inesperado num disparo: ") + e.what());
        return "o motor não conseguiu cumprir o pedido";
      }
    });
    links.start();
    // A entrada SDI de fundo dos monitores: a que ficou gravada em definicoes.json.
    InputService input(loop, settingsFile);
    input.start();
    // O MOS: um sistema de redação manda os seus alinhamentos. Só abre as portas se mos.json o pedir.
    MosService mos(config.workspace, rundown.desk(), rundown.store(), [&] { rundown.saveSession(); });
    mos.start();
    // Os presets: os que se instalam com o programa e os da pasta presets\ da pasta de trabalho.
    const std::filesystem::path libraryDir =
        !config.library.empty() ? config.library : std::filesystem::path(QCoreApplication::applicationDirPath().toStdWString()) / L"biblioteca";
    PresetLibrary presets(libraryDir, config.workspace / "presets");
    server.attach(loop, library, director, outputs, rundown, presets, config.workspace, links, data, mos, input);
    JournalWriter journal(loop, config.workspace / "estado" / "no-ar.json");

    // Vigia o render: gráfica perdida ou frames parados fecham o motor, para a guarda o relançar.
    QTimer watch;
    QElapsedTimer uptime;
    uptime.start();
    StallDetector stall(3.0);
    QObject::connect(&watch, &QTimer::timeout, &app, [&] {
      if (loop.deviceLost()) QCoreApplication::exit(kExitGpuLost);
      else if (stall.stalled(loop.framesDelivered(), static_cast<double>(uptime.elapsed()) / 1000.0)) {
        logLine("o render deixou de produzir frames; o motor fecha já para ser relançado");
        TerminateProcess(GetCurrentProcess(), static_cast<UINT>(kExitStalled));  // sem esperar por um fio que está parado
      }
    });
    watch.start(250);

    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    logLine("pronto: API em 127.0.0.1:" + std::to_string(config.port) + ", WebSocket em 127.0.0.1:" + std::to_string(config.port + 1));

    const int code = QCoreApplication::exec();
    loop.stop();
    // Fecho a pedido: quem fecha de propósito tira do ar. O diário fica vazio, para nada voltar sozinho
    // no arranque seguinte. (Depois de uma falha o diário fica como estava, e é por ele que se repõe.)
    if (code == kExitOk && !writeFileAtomically(config.workspace / "estado" / "no-ar.json", "{\"version\":1,\"layers\":[]}\n"))
      logLine("não consegui limpar o diário do que estava no ar");
    if (code == kExitOk) rundown.closeSession();
    logLine("a fechar com o código " + std::to_string(code));
    return code;
  } catch (const std::exception& e) {
    logLine(std::string("falha: ") + e.what());
    return kExitFailure;
  }
}
