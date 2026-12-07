#include <doctest/doctest.h>
#include <smartcg/core/scene_json.h>
#include <smartcg/outputs/display_output.h>
#include <smartcg/render/compositor.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <thread>

using namespace smartcg;

TEST_CASE("há pelo menos um ecrã e exatamente um principal") {
  auto displays = listDisplays(); REQUIRE(!displays.empty());
  CHECK(std::count_if(displays.begin(), displays.end(), [](auto& d) { return d.primary; }) == 1);
}

TEST_CASE("os ecrãs contam-se a partir de 1 e têm medidas reais") {
  auto displays = listDisplays(); std::set<int> seen;
  for (std::size_t i = 0; i < displays.size(); i++) {
    const auto& d = displays[i];
    CHECK(d.index == static_cast<int>(i) + 1); CHECK(seen.insert(d.index).second);
    CHECK(d.width >= 640); CHECK(d.height >= 480); CHECK(d.refreshHz >= 23); CHECK(d.refreshHz <= 500); CHECK_FALSE(d.name.empty());
  }
  CHECK(rateForRefresh(50).fps() == doctest::Approx(50)); CHECK(rateForRefresh(59).fps() == doctest::Approx(59.94).epsilon(0.001));
  CHECK(rateForRefresh(60).fps() == doctest::Approx(60)); CHECK(rateForRefresh(0).fps() == doctest::Approx(60));
}

TEST_CASE("saída no ecrã principal abre em janela, apresenta e fecha") {
  auto gpu = GpuDevice::create(false); Compositor c(gpu, 1920, 1080);
  c.begin(); c.drawRect({0, 0, 1920, 1080}, parseColor("#3FC1F2"), 0); c.end();
  auto displays = listDisplays(); auto primary = *std::ranges::find_if(displays, [](auto& d) { return d.primary; });
  DisplayOutput out(gpu, primary, OutputContent::Fill); REQUIRE(out.start());
  for (int i = 0; i < 30; i++) CHECK(out.present(c.result(), true));
  CHECK(out.stats().delivered == 30); out.stop();
}

TEST_CASE("fechar a janela perde a saída, sem rebentar; e o ritmo é o do ecrã") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  c.begin(); c.drawRect({0, 0, 640, 360}, parseColor("#12355B"), 0); c.end();
  auto displays = listDisplays(); auto primary = *std::ranges::find_if(displays, [](auto& d) { return d.primary; });
  DisplayOutput out(gpu, primary, OutputContent::Key); REQUIRE(out.start());
  CHECK(out.content() == OutputContent::Key); CHECK(out.rate().fps() == doctest::Approx(primary.refreshHz).epsilon(0.01));
  auto begin = std::chrono::steady_clock::now();
  for (int i = 0; i < 20; i++) CHECK(out.present(c.result(), true));
  double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
  CHECK(seconds > 15.0 / primary.refreshHz);                       // esperou pelo ecrã: não disparou os frames todos de uma vez
  REQUIRE(out.window() != nullptr);
  PostMessageW(out.window(), WM_CLOSE, 0, 0);
  bool lost = false;
  for (int i = 0; i < 100 && !lost; i++) { lost = !out.present(c.result(), true); }
  CHECK(lost); CHECK(out.lost()); CHECK_FALSE(out.present(c.result(), true));
  out.stop(); out.stop();                                          // parar duas vezes não faz mal
}

TEST_CASE("ecrã reconfigurado durante a emissão: a saída perde-se e a janela fecha") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  c.begin(); c.end();
  auto displays = listDisplays(); auto changed = *std::ranges::find_if(displays, [](auto& d) { return d.primary; });
  // Faz de conta que é um ecrã de saída que, entretanto, mudou de tamanho.
  changed.primary = false; changed.width = 320; changed.height = 180;
  DisplayOutput out(gpu, changed, OutputContent::Fill); REQUIRE(out.start());
  CHECK(out.present(c.result(), false)); CHECK_FALSE(out.lost());
  PostMessageW(out.window(), WM_DISPLAYCHANGE, 32, MAKELPARAM(1920, 1080));   // o Windows avisa que os ecrãs mudaram
  bool lost = false;
  for (int i = 0; i < 100 && !lost; i++) { lost = !out.present(c.result(), true); }
  CHECK(lost); CHECK(out.lost()); CHECK(out.window() == nullptr);
}

TEST_CASE("com a janela à vista, o ritmo vem do ecrã e não do temporizador") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  c.begin(); c.drawRect({0, 0, 640, 360}, parseColor("#3FC1F2"), 0); c.end();
  auto displays = listDisplays(); auto primary = *std::ranges::find_if(displays, [](auto& d) { return d.primary; });
  DisplayOutput out(gpu, primary, OutputContent::Fill); REQUIRE(out.start());
  CHECK(out.displayIndex() == primary.index);
  SetForegroundWindow(out.window());
  for (int i = 0; i < 60; i++) REQUIRE(out.present(c.result(), true));
  // Se o temporizador marcasse o passo, a fila do ecrã nunca enchia e o programa ficava mais lento do que o monitor.
  CHECK(out.timerPacedFrames() <= 5);
  out.stop();
}

TEST_CASE("janela minimizada: o relógio do sistema marca o passo sem atrasar o programa") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  c.begin(); c.end();
  auto displays = listDisplays(); auto primary = *std::ranges::find_if(displays, [](auto& d) { return d.primary; });
  DisplayOutput out(gpu, primary, OutputContent::Fill); REQUIRE(out.start());
  ShowWindow(out.window(), SW_MINIMIZE);
  for (int i = 0; i < 10; i++) REQUIRE(out.present(c.result(), true));      // deixa a janela minimizar
  // Mede-se até três vezes: num PC ocupado (um arranque, um antivírus a olhar para um executável novo) um despertar
  // do sistema pode demorar muito mais, e o que se quer provar é o ritmo estável, não que o Windows nunca se atrase.
  bool steady = false;
  for (int attempt = 0; attempt < 3 && !steady; attempt++) {
    const auto pacedBefore = out.timerPacedFrames();
    const auto droppedBefore = out.stats().dropped;
    const auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; i++) REQUIRE(out.present(c.result(), true));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    CHECK(out.timerPacedFrames() - pacedBefore == 100);
    const double expected = 100 * out.rate().frameDuration();   // o atraso de cada despertar não se acumula
    steady = std::abs(seconds - expected) <= 0.008 * expected && out.stats().dropped == droppedBefore;
  }
  CHECK(steady);
  out.stop();
}
