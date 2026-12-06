#include <doctest/doctest.h>
#include <smartcg/core/journal.h>
#include <smartcg/outputs/null_output.h>
#include <smartcg/render/layer_preparer.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "engine_helpers.h"
#include "frame_loop.h"
#include "scene_library.h"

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
