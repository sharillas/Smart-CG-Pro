#include <doctest/doctest.h>
#include <smartcg/core/journal.h>
#include <smartcg/core/monitor_frame.h>
#include <smartcg/outputs/null_output.h>
#include <smartcg/render/layer_preparer.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "engine_helpers.h"
#include "frame_loop.h"
#include "scene_library.h"

#include <windows.h>

using namespace smartcg;

namespace {

// Um relógio simulado que conta as alocações do fio de render entre dois frames seguidos.
class CountingOutput : public NullOutput {
 public:
  using NullOutput::NullOutput;
  bool present(ID3D11ShaderResourceView* composite, bool waitForClock) override {
    const std::size_t now = threadAllocCount();
    if (frames_ > 0 && now - last_ > worst_) worst_ = now - last_;
    last_ = now;
    frames_++;
    return NullOutput::present(composite, waitForClock);
  }
  void reset() { worst_ = 0; }
  std::size_t worst() const { return worst_; }
  int frames() const { return frames_; }

 private:
  std::atomic<std::size_t> last_{0}, worst_{0};
  std::atomic<int> frames_{0};
};

std::vector<std::unique_ptr<IOutput>> single(std::unique_ptr<IOutput> output) {
  std::vector<std::unique_ptr<IOutput>> outputs;
  outputs.push_back(std::move(output));
  return outputs;
}

// Um relógio simulado que se apresenta como ecrã ou como placa SDI, e conta quantas vezes marcou o ritmo.
class KindOutput : public NullOutput {
 public:
  KindOutput(FrameRate rate, OutputKind kind) : NullOutput(rate), kind_(kind) {}
  OutputKind kind() const override { return kind_; }
  int deviceIndex() const override { return kind_ == OutputKind::Sdi ? 1 : 0; }
  std::string format() const override { return kind_ == OutputKind::Sdi ? "1080p25" : ""; }
  OutputStats stats() const override {
    OutputStats s = NullOutput::stats();
    if (kind_ == OutputKind::Sdi) { s.late = late; s.reference = reference; }
    return s;
  }
  bool present(ID3D11ShaderResourceView* composite, bool waitForClock) override {
    if (waitForClock) waited_++;
    return NullOutput::present(composite, waitForClock);
  }
  void afterLoss() override { afterLossCalls++; }
  int waited() const { return waited_; }
  std::atomic<int> afterLossCalls{0};
  std::atomic<std::uint64_t> late{0};
  std::atomic<Reference> reference{Reference::Locked};

 private:
  OutputKind kind_;
  std::atomic<int> waited_{0};
};

// A zona de memória dos monitores, aberta pelo nome que vem no estado, como o Studio faz.
struct MonitorZone {
  HANDLE mapping = nullptr;
  const void* base = nullptr;
  std::size_t bytes = 0;
  MonitorLayout layout{};
  std::vector<std::uint8_t> pixels;
  std::uint64_t frames[3] = {0, 0, 0};

  explicit MonitorZone(const std::string& name) {
    const std::wstring wide(name.begin(), name.end());
    mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, wide.c_str());
    if (!mapping) return;
    base = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    MEMORY_BASIC_INFORMATION info{};
    if (base && VirtualQuery(base, &info, sizeof info)) bytes = info.RegionSize;
    if (monitorLayout(base, bytes, layout)) pixels.resize(static_cast<std::size_t>(layout.width) * static_cast<std::size_t>(layout.height) * 4);
  }
  ~MonitorZone() {
    if (base) UnmapViewOfFile(base);
    if (mapping) CloseHandle(mapping);
  }
  // Lê a imagem se houver uma nova e diz quantos píxeis dela têm alguma coisa (alfa acima de zero); -1 sem imagem nova.
  int painted(int index) {
    if (pixels.empty() || !readImage(base, bytes, index, pixels.data(), &frames[index])) return -1;
    int count = 0;
    for (std::size_t i = 3; i < pixels.size(); i += 4) count += pixels[i] != 0;
    return count;
  }
};

// O oráculo de exemplo já pronto a desenhar com estes campos.
std::shared_ptr<const LayerResources> ready(LayerPreparer& preparer, const FieldValues& fields) {
  return preparer.prepare(exampleScene(), fields, std::filesystem::path(EXEMPLOS_DIR) / "cenas" / "oraculo-de-exemplo", nullptr);
}

}  // namespace

TEST_CASE("o ciclo de frames põe no ar, mede e sobrevive a uma saída perdida") {
  TempWorkspace ws; ws.copyExample(); auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  auto master = std::make_unique<NullOutput>(kRate50); auto extra = std::make_unique<NullOutput>(kRate50); auto* extraPtr = extra.get();
  std::vector<std::unique_ptr<IOutput>> outs; outs.push_back(std::move(master)); outs.push_back(std::move(extra));
  loop.setOutputs(std::move(outs)); loop.start();
  LayerPreparer preparer(gpu);
  REQUIRE(loop.submit({Command::Type::Take, 10, exampleScene(), {{"f0", "João Ferreira"}}, ready(preparer, {{"f0", "João Ferreira"}})}));
  waitUntil([&] { auto s = loop.status(); return !s.layers.empty() && s.layers[0].state == "hold"; }, 2.0);
  auto s = loop.status(); CHECK(s.layers[0].fields.at("f0") == "João Ferreira"); CHECK(s.fps == doctest::Approx(50).epsilon(0.1));
  CHECK(s.renderMs < 10.0); CHECK(loop.programPng(480).size() > 1000);
  extraPtr->failNextPresent(); std::this_thread::sleep_for(std::chrono::milliseconds(200));
  s = loop.status(); CHECK(s.outputs[1].status == "perdida"); CHECK(s.outputs[0].status == "ok"); CHECK(s.layers.size() == 1);
  loop.stop();
}

TEST_CASE("frames estáveis do ciclo completo não alocam memória") {
  TempWorkspace ws; ws.copyExample(); auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  auto counting = std::make_unique<CountingOutput>(kRate50); auto* counter = counting.get();
  loop.setOutputs(single(std::move(counting))); loop.start();
  LayerPreparer preparer(gpu);
  REQUIRE(loop.submit({Command::Type::Restore, 10, exampleScene(), {}, ready(preparer, {})}));
  REQUIRE(loop.submit({Command::Type::Restore, 12, exampleScene(), {{"f0", "Ana"}}, ready(preparer, {{"f0", "Ana"}})}));
  REQUIRE(waitUntil([&] { return loop.status().layers.size() == 2; }, 2.0));
  std::this_thread::sleep_for(std::chrono::milliseconds(200));       // deixa assentar
  counter->reset();
  const int before = counter->frames();
  std::this_thread::sleep_for(std::chrono::milliseconds(600));       // cerca de 30 frames sem comandos
  CHECK(counter->frames() - before > 20);
  CHECK(counter->worst() == 0);
  loop.stop();
}

TEST_CASE("rajada de comandos: o excesso é recusado e o ritmo mantém-se") {
  TempWorkspace ws; ws.copyExample(); auto gpu = GpuDevice::create(true); SceneLibrary lib(ws.path() / "cenas");
  FrameLoop loop(gpu, 1920, 1080);
  loop.setOutputs(single(std::make_unique<NullOutput>(kRate50))); loop.start();
  auto scene = lib.load("oraculo-de-exemplo");
  int accepted = 0, refused = 0;
  for (int i = 0; i < 5000; i++) (loop.submit({Command::Type::Take, 1 + i % 20, scene, {}}) ? accepted : refused)++;
  CHECK(accepted >= 1024); CHECK(refused > 0);
  std::this_thread::sleep_for(std::chrono::milliseconds(700));
  auto s = loop.status(); CHECK(s.fps == doctest::Approx(50).epsilon(0.1)); CHECK(s.layers.size() == 20);
  CHECK(loop.submit({Command::Type::ClearAll}));                     // depois da rajada volta a aceitar
  REQUIRE(waitUntil([&] { return loop.status().layers.empty(); }, 2.0));
  loop.stop();
}

TEST_CASE("um comando sem recursos fica no estado mas não é desenhado; com recursos aparece no programa") {
  TempWorkspace ws; ws.copyExample(); auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  loop.setOutputs(single(std::make_unique<NullOutput>(kRate50))); loop.start();
  REQUIRE(waitUntil([&] { return loop.status().fps > 40; }, 2.0));
  const auto empty = loop.programPng(480);
  REQUIRE(loop.submit({Command::Type::Restore, 10, exampleScene(), {}}));
  REQUIRE(waitUntil([&] { return loop.status().layers.size() == 1; }, 2.0));
  CHECK(loop.programPng(480) == empty);                              // nada desenhado: igual ao programa vazio
  LayerPreparer preparer(gpu);
  REQUIRE(loop.submit({Command::Type::Restore, 10, exampleScene(), {}, ready(preparer, {})}));
  REQUIRE(waitUntil([&] { return loop.programPng(480) != empty; }, 2.0));
  loop.stop();
}

TEST_CASE("trocar as saídas com o ciclo a correr; sem saídas fica o relógio interno; o diário acompanha") {
  TempWorkspace ws; ws.copyExample(); auto gpu = GpuDevice::create(true); SceneLibrary lib(ws.path() / "cenas");
  FrameLoop loop(gpu, 1280, 720);
  loop.start();                                                      // sem setOutputs: relógio interno
  REQUIRE(waitUntil([&] { return loop.status().fps > 40; }, 2.0));
  CHECK(loop.status().outputs.size() == 1); CHECK(loop.status().width == 1280); CHECK(loop.status().maxLayers == 20);
  const auto version = loop.stateVersion();
  loop.setOutputs(single(std::make_unique<NullOutput>(kRate25)));
  REQUIRE(waitUntil([&] { return loop.status().outputs[0].name.find("25") != std::string::npos; }, 2.0));
  CHECK(loop.stateVersion() > version);
  REQUIRE(loop.submit({Command::Type::Restore, 7, lib.load("oraculo-de-exemplo"), {{"f1", "Realizador"}}}));
  REQUIRE(waitUntil([&] { return parseJournal(loop.journal()).size() == 1; }, 2.0));
  CHECK(parseJournal(loop.journal())[0].fields.at("f1") == "Realizador");
  loop.setOutputs({});
  REQUIRE(waitUntil([&] { return loop.status().outputs[0].name.find("50") != std::string::npos; }, 2.0));
  CHECK_FALSE(loop.deviceLost());
  loop.stop(); loop.stop();
  CHECK(loop.programPng(320).empty());                               // parado: não fica à espera para sempre
}

TEST_CASE("uma saída SDI marca o ritmo mesmo que não seja a primeira") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  auto display = std::make_unique<KindOutput>(kRate60, OutputKind::Display); auto* displayPtr = display.get();
  auto sdi = std::make_unique<KindOutput>(kRate25, OutputKind::Sdi); auto* sdiPtr = sdi.get();
  std::vector<std::unique_ptr<IOutput>> outs; outs.push_back(std::move(display)); outs.push_back(std::move(sdi));
  loop.setOutputs(std::move(outs)); loop.start();
  REQUIRE(waitUntil([&] { return sdiPtr->waited() > 10; }, 3.0));
  CHECK(displayPtr->waited() == 0);
  REQUIRE(waitUntil([&] { return loop.status().fps > 20 && loop.status().fps < 30; }, 3.0));   // 25, o ritmo da placa
  sdiPtr->failNextPresent();                                           // perdida a placa, passa a marcar o ecrã
  REQUIRE(waitUntil([&] { return displayPtr->waited() > 5; }, 3.0));
  loop.stop();
}

TEST_CASE("o estado traz o tipo, o formato, a referência e os contadores de cada saída, e acompanha-os") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  auto sdi = std::make_unique<KindOutput>(kRate50, OutputKind::Sdi); auto* sdiPtr = sdi.get();
  auto display = std::make_unique<KindOutput>(kRate50, OutputKind::Display);
  std::vector<std::unique_ptr<IOutput>> outs; outs.push_back(std::move(sdi)); outs.push_back(std::move(display));
  loop.setOutputs(std::move(outs)); loop.start();
  REQUIRE(waitUntil([&] { return loop.status().outputs.size() == 2; }, 2.0));
  auto o = loop.status().outputs;
  CHECK(o[0].kind == "sdi"); CHECK(o[0].format == "1080p25"); CHECK(o[0].device == 1); CHECK(o[0].reference == "locked");
  CHECK(o[1].kind == "display"); CHECK(o[1].format == ""); CHECK(o[1].reference == ""); CHECK(o[1].device == 0);
  const auto version = loop.stateVersion();
  sdiPtr->late = 7; sdiPtr->reference = Reference::Unlocked;
  REQUIRE(waitUntil([&] { return loop.status().outputs[0].late == 7; }, 2.0));
  CHECK(loop.status().outputs[0].reference == "unlocked");
  CHECK(loop.stateVersion() > version);                                // perder a referência é uma mudança de estado
  loop.stop();
}

TEST_CASE("sem saídas o estado mostra o relógio interno") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  loop.start();
  REQUIRE(waitUntil([&] { return loop.status().fps > 40; }, 2.0));
  CHECK(loop.status().outputs.at(0).kind == "clock");
  loop.stop();
}

TEST_CASE("frames estáveis com uma saída SDI não alocam, mesmo a atualizar os contadores") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  auto counting = std::make_unique<CountingOutput>(kRate50); auto* counter = counting.get();
  auto sdi = std::make_unique<KindOutput>(kRate50, OutputKind::Sdi); auto* sdiPtr = sdi.get();
  std::vector<std::unique_ptr<IOutput>> outs; outs.push_back(std::move(counting)); outs.push_back(std::move(sdi));
  loop.setOutputs(std::move(outs)); loop.start();
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  counter->reset();
  for (int i = 0; i < 6; i++) { sdiPtr->late++; sdiPtr->reference = i % 2 ? Reference::Locked : Reference::Unlocked; std::this_thread::sleep_for(std::chrono::milliseconds(120)); }
  CHECK(counter->worst() == 0);
  loop.stop();
}

TEST_CASE("quando start volta, o estado e o diário já têm o que foi pedido antes de arrancar") {
  // O motor só começa a responder à API depois de start: a primeira resposta tem de trazer o que foi reposto.
  for (int round = 0; round < 5; round++) {
    auto gpu = GpuDevice::create(true);
    FrameLoop loop(gpu, 1920, 1080);
    loop.setOutputs(single(std::make_unique<NullOutput>(kRate50)));
    LayerPreparer preparer(gpu);
    REQUIRE(loop.submit({Command::Type::Restore, 10, exampleScene(), {{"f0", "Ana"}}, ready(preparer, {{"f0", "Ana"}})}));
    REQUIRE(loop.submit({Command::Type::Restore, 12, exampleScene(), {}, ready(preparer, {})}));
    loop.start();
    const EngineStatus status = loop.status();                         // sem esperar por nada
    CHECK(status.layers.size() == 2);
    CHECK(parseJournal(loop.journal()).size() == 2);
    loop.stop();
  }
}

TEST_CASE("start sem nada para repor também volta com o estado publicado, e não fica preso se o ciclo parar logo") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  const auto started = std::chrono::steady_clock::now();
  loop.start();
  CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(2));
  CHECK_FALSE(loop.journal().empty());                                 // o diário vazio é "[]"-like, não a cadeia vazia
  loop.start();                                                        // segunda chamada: nada a fazer
  loop.stop();
}

TEST_CASE("o ciclo avisa uma saída perdida, uma só vez, para ela largar o que segura") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  auto sdi = std::make_unique<KindOutput>(kRate50, OutputKind::Sdi); auto* sdiPtr = sdi.get();
  loop.setOutputs(single(std::move(sdi))); loop.start();
  std::this_thread::sleep_for(std::chrono::milliseconds(150));
  CHECK(sdiPtr->afterLossCalls == 0);
  sdiPtr->failNextPresent();
  REQUIRE(waitUntil([&] { return sdiPtr->afterLossCalls == 1; }, 2.0));
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  CHECK(sdiPtr->afterLossCalls == 1);
  CHECK(loop.status().outputs.at(0).status == "perdida");
  loop.stop();
}

TEST_CASE("trocar saídas ficando com algumas: as que ficam não são fechadas nem deixam de receber frames") {
  struct Tracked : NullOutput {
    Tracked(FrameRate rate, std::atomic<int>& closed, std::atomic<int>& presented) : NullOutput(rate), closed_(closed), presented_(presented) {}
    ~Tracked() override { closed_++; }
    bool present(ID3D11ShaderResourceView* composite, bool waitForClock) override { presented_++; return NullOutput::present(composite, waitForClock); }
    std::atomic<int>& closed_; std::atomic<int>& presented_;
  };
  std::atomic<int> closedA{0}, closedB{0}, closedC{0}, shownA{0}, shownB{0}, shownC{0};
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  auto a = std::make_unique<Tracked>(kRate50, closedA, shownA); IOutput* keepMe = a.get();
  std::vector<std::unique_ptr<IOutput>> first; first.push_back(std::move(a)); first.push_back(std::make_unique<Tracked>(kRate50, closedB, shownB));
  loop.setOutputs(std::move(first)); loop.start();
  REQUIRE(waitUntil([&] { return shownA > 5 && shownB > 5; }, 2.0));

  std::vector<std::unique_ptr<IOutput>> added; added.push_back(std::make_unique<Tracked>(kRate50, closedC, shownC));
  loop.setOutputs(std::move(added), [keepMe](const IOutput& output) { return &output == keepMe; });
  CHECK(closedA == 0); CHECK(closedB == 1);                             // quando setOutputs volta, a que saiu já está fechada
  const int before = shownA;
  REQUIRE(waitUntil([&] { return shownC > 5; }, 2.0));
  CHECK(shownA > before);                                               // a que ficou continua a receber frames
  CHECK(loop.status().outputs.size() == 2);

  loop.setOutputs({}, [](const IOutput&) { return true; });             // manter tudo e não juntar nada: nada muda
  CHECK(closedA == 0); CHECK(closedC == 0); CHECK(loop.status().outputs.size() == 2);
  loop.stop();
  loop.setOutputs({}, [keepMe](const IOutput& output) { return &output == keepMe; });   // com o ciclo parado também
  CHECK(closedC == 1); CHECK(closedA == 0);
}

TEST_CASE("os problemas das saídas ficam no estado até serem limpos") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  CHECK(loop.status().outputProblems.empty());
  const auto version = loop.stateVersion();
  loop.setOutputProblems({"a placa SDI 1 não existe"});
  CHECK(loop.status().outputProblems == std::vector<std::string>{"a placa SDI 1 não existe"});
  CHECK(loop.stateVersion() > version);
  loop.setOutputProblems({});
  CHECK(loop.status().outputProblems.empty());
}

TEST_CASE("a antevisão vê-se à parte e nunca aparece no programa, no estado nem no diário") {
  TempWorkspace ws; ws.copyExample(); auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  loop.setOutputs(single(std::make_unique<NullOutput>(kRate50))); loop.start();
  REQUIRE(waitUntil([&] { return loop.status().fps > 40; }, 2.0));
  const auto emptyProgram = loop.programPng(480), emptyPreview = loop.previewPng(480);
  CHECK(emptyPreview.size() > 1000);
  LayerPreparer preparer(gpu);
  REQUIRE(loop.submit({Command::Type::Preview, 0, exampleScene(), {{"f0", "Ana"}}, ready(preparer, {{"f0", "Ana"}})}));
  REQUIRE(waitUntil([&] { return loop.previewPng(480) != emptyPreview; }, 2.0));
  const auto withAna = loop.previewPng(480);
  CHECK(loop.programPng(480) == emptyProgram);
  CHECK(loop.status().layers.empty());
  CHECK(parseJournal(loop.journal()).empty());
  // Outro texto: a antevisão muda. Sem cena: fica vazia outra vez.
  REQUIRE(loop.submit({Command::Type::Preview, 0, exampleScene(), {{"f0", "Bruno Almeida"}}, ready(preparer, {{"f0", "Bruno Almeida"}})}));
  REQUIRE(waitUntil([&] { const auto png = loop.previewPng(480); return png != withAna && png != emptyPreview; }, 2.0));
  REQUIRE(loop.submit({Command::Type::Preview}));
  REQUIRE(waitUntil([&] { return loop.previewPng(480) == emptyPreview; }, 2.0));
  CHECK(loop.programPng(480) == emptyProgram);
  loop.stop();
}

TEST_CASE("o Programa e a Antevisão chegam à zona de memória dos monitores, cada um na sua imagem") {
  TempWorkspace ws; ws.copyExample(); auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  loop.setOutputs(single(std::make_unique<NullOutput>(kRate50))); loop.start();
  const EngineStatus status = loop.status();
  REQUIRE_FALSE(status.monitorsName.empty());
  CHECK(status.monitorsWidth == 960); CHECK(status.monitorsHeight == 540);
  MonitorZone zone(status.monitorsName);
  REQUIRE(zone.layout.width == 960); CHECK(zone.layout.height == 540); CHECK(zone.layout.images == 3);

  // Sem nada no ar nem na antevisão, as duas imagens chegam vazias.
  int program = -1, preview = -1;
  REQUIRE(waitUntil([&] { program = zone.painted(0); return program >= 0; }, 2.0));
  REQUIRE(waitUntil([&] { preview = zone.painted(1); return preview >= 0; }, 2.0));
  CHECK(program == 0); CHECK(preview == 0);

  // Só a antevisão: a imagem 1 ganha o grafismo e a 0 continua vazia.
  LayerPreparer preparer(gpu);
  REQUIRE(loop.submit({Command::Type::Preview, 0, exampleScene(), {}, ready(preparer, {})}));
  REQUIRE(waitUntil([&] { const int n = zone.painted(1); return n > 1000; }, 2.0));
  for (int i = 0; i < 5; i++) {
    REQUIRE(waitUntil([&] { program = zone.painted(0); return program >= 0; }, 2.0));   // o Programa continua a chegar
    CHECK(program == 0);
  }
  // Só o programa: a imagem 0 ganha o grafismo.
  REQUIRE(loop.submit({Command::Type::Preview}));
  REQUIRE(loop.submit({Command::Type::Restore, 10, exampleScene(), {}, ready(preparer, {})}));
  REQUIRE(waitUntil([&] { const int n = zone.painted(0); return n > 1000; }, 2.0));
  REQUIRE(waitUntil([&] { const int n = zone.painted(1); return n == 0; }, 2.0));
  loop.stop();
}

TEST_CASE("com os monitores a serem alimentados o ciclo mantém o ritmo e não perde frames") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  loop.setOutputs(single(std::make_unique<NullOutput>(kRate50))); loop.start();
  MonitorZone zone(loop.status().monitorsName);
  int images = 0;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 1500) { if (zone.painted(0) >= 0) images++; QThread::msleep(2); }
  const EngineStatus status = loop.status();
  CHECK(images >= 20);          // perto de 25 por segundo
  CHECK(images <= 45);          // e não mais: não se lê a gráfica a cada frame
  CHECK(status.fps > 40);
  CHECK(status.framesDropped == 0);
  loop.stop();
}

TEST_CASE("o palco do editor é um terceiro grafismo: não aparece no programa, na antevisão, no estado nem no diário") {
  TempWorkspace ws; ws.copyExample(); auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  loop.setOutputs(single(std::make_unique<NullOutput>(kRate50))); loop.start();
  REQUIRE(waitUntil([&] { return loop.status().fps > 40; }, 2.0));
  const auto emptyProgram = loop.programPng(480), emptyPreview = loop.previewPng(480), emptyStage = loop.editorPng(480);
  MonitorZone zone(loop.status().monitorsName);
  int stage = -1;
  REQUIRE(waitUntil([&] { stage = zone.painted(2); return stage >= 0; }, 2.0));
  CHECK(stage == 0);

  LayerPreparer preparer(gpu);
  REQUIRE(loop.submit({Command::Type::Editor, 1, exampleScene(), {}, ready(preparer, {}), 0.0}));
  REQUIRE(waitUntil([&] { return loop.editorPng(480) != emptyStage; }, 2.0));
  const auto hold = loop.editorPng(480);
  CHECK(loop.programPng(480) == emptyProgram); CHECK(loop.previewPng(480) == emptyPreview);
  CHECK(loop.status().layers.empty()); CHECK(parseJournal(loop.journal()).empty());
  REQUIRE(waitUntil([&] { const int n = zone.painted(2); return n > 1000; }, 2.0));

  // O instante pedido é o que se vê: a meio da entrada é diferente da permanência, e fica parado.
  REQUIRE(loop.submit({Command::Type::Editor, 0, exampleScene(), {}, ready(preparer, {}), 0.2}));
  REQUIRE(waitUntil([&] { const auto png = loop.editorPng(480); return png != hold && png != emptyStage; }, 2.0));
  const auto mid = loop.editorPng(480);
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  CHECK(loop.editorPng(480) == mid);
  // No princípio da entrada o oráculo ainda não se vê (opacidade 0).
  REQUIRE(loop.submit({Command::Type::Editor, 0, exampleScene(), {}, ready(preparer, {}), 0.0}));
  REQUIRE(waitUntil([&] { return loop.editorPng(480) == emptyStage; }, 2.0));
  // Sem cena: palco vazio.
  REQUIRE(loop.submit({Command::Type::Editor, 1, exampleScene(), {}, ready(preparer, {}), 0.0}));
  REQUIRE(waitUntil([&] { return loop.editorPng(480) == hold; }, 2.0));
  REQUIRE(loop.submit({Command::Type::Editor}));
  REQUIRE(waitUntil([&] { return loop.editorPng(480) == emptyStage; }, 2.0));
  loop.stop();
}

namespace {

// Uma entrada SDI a fingir: um frame de uma cor só, 16:9, com sinal à vontade do teste.
class FakeInput final : public ISdiInput {
 public:
  explicit FakeInput(std::atomic<bool>* destroyed = nullptr) : destroyed_(destroyed) {}
  ~FakeInput() override { if (destroyed_) *destroyed_ = true; }
  std::string name() const override { return "Entrada de teste"; }
  SdiInputStatus status() const override { return {signal, "1080i50", sequence_.load()}; }
  bool copyLatest(SdiInputFrame& out, std::uint64_t after) override {
    if (sequence_ <= after) return false;
    out.width = 64; out.height = 36; out.sequence = sequence_;
    out.bgra.resize(64 * 36 * 4);
    for (std::size_t i = 0; i < out.bgra.size(); i += 4) { out.bgra[i] = 200; out.bgra[i + 1] = 100; out.bgra[i + 2] = 50; out.bgra[i + 3] = 255; }
    return true;
  }
  void next() { sequence_++; }
  std::atomic<bool> signal{true};

 private:
  std::atomic<std::uint64_t> sequence_{1};
  std::atomic<bool>* destroyed_;
};

}  // namespace

TEST_CASE("uma entrada SDI é o fundo do Programa e da Antevisão nos monitores, e só nos monitores") {
  auto gpu = GpuDevice::create(true);
  FrameLoop loop(gpu, 1920, 1080);
  loop.setOutputs(single(std::make_unique<NullOutput>(kRate50))); loop.start();
  MonitorZone zone(loop.status().monitorsName);
  const int all = zone.layout.width * zone.layout.height;
  int painted = -1;
  REQUIRE(waitUntil([&] { painted = zone.painted(0); return painted >= 0; }, 2.0));
  CHECK(painted == 0);                                     // sem entrada: transparente
  CHECK_FALSE(loop.inputInfo().open);

  std::atomic<bool> destroyed{false};
  auto input = std::make_unique<FakeInput>(&destroyed);
  FakeInput* fake = input.get();
  const auto programBefore = loop.programPng(480);
  loop.setInput(std::move(input));
  CHECK(loop.inputInfo().open);
  CHECK(loop.inputInfo().name == "Entrada de teste");
  CHECK(loop.inputInfo().status.signal);
  // O Programa e a Antevisão passam a ter vídeo em todos os píxeis, mesmo sem nada no ar nem na antevisão.
  REQUIRE(waitUntil([&] { painted = zone.painted(0); return painted == all; }, 3.0));
  CHECK(zone.pixels[0] == 200); CHECK(zone.pixels[1] == 100); CHECK(zone.pixels[2] == 50); CHECK(zone.pixels[3] == 255);
  REQUIRE(waitUntil([&] { painted = zone.painted(1); return painted == all; }, 3.0));
  int updates = 0;
  QElapsedTimer timer; timer.start();
  while (timer.elapsed() < 600) { if (zone.painted(1) >= 0) updates++; QThread::msleep(2); }
  CHECK(updates >= 5);                                     // a antevisão acompanha o vídeo sem ninguém lhe mexer
  CHECK(zone.painted(2) <= 0);                             // o palco do editor não leva vídeo
  CHECK(loop.programPng(480) == programBefore);            // o que o Studio pede como PNG e as saídas não o levam

  // Sem sinal, os monitores voltam a ser transparentes.
  fake->signal = false;
  fake->next();
  REQUIRE(waitUntil([&] { painted = zone.painted(0); return painted == 0; }, 3.0));

  // Fechar a entrada fecha-a mesmo.
  loop.setInput(nullptr);
  CHECK_FALSE(loop.inputInfo().open);
  REQUIRE(waitUntil([&] { return destroyed.load(); }, 2.0));
  loop.stop();
}
