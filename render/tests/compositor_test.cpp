#include <doctest/doctest.h>
#include <smartcg/render/compositor.h>
#include <smartcg/render/strings.h>

#include "render_helpers.h"

using namespace smartcg;

TEST_CASE("retângulo opaco com a cor exata e fundo transparente") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  c.begin(); c.drawRect({100, 100, 200, 100}, parseColor("#12355B"), 0); c.end();
  auto px = readBgra8(gpu, c.target());
  CHECK(pixel(px, 640, 200, 150) == std::array<int,4>{0x5B, 0x35, 0x12, 255});
  CHECK(pixel(px, 640, 50, 50) == std::array<int,4>{0, 0, 0, 0});
  CHECK(pixel(px, 640, 99, 150)[3] == 0); CHECK(pixel(px, 640, 100, 150)[3] == 255);    // aresta ao píxel
}

TEST_CASE("opacidade premultiplica, deslocamento move, camadas misturam") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  c.begin(); c.drawRect({0, 0, 100, 100, 0.5f, 10, 20}, parseColor("#FFFFFF"), 0); c.end();
  auto px = readBgra8(gpu, c.target());
  for (int ch : pixel(px, 640, 60, 70)) CHECK(ch == doctest::Approx(128).epsilon(0.01));
  CHECK(pixel(px, 640, 5, 5)[3] == 0);                                                    // já saiu dali
  c.begin(); c.drawRect({0, 0, 100, 100}, parseColor("#FF0000"), 0);
  c.drawRect({0, 0, 100, 100, 0.5f}, parseColor("#0000FF"), 0); c.end();
  auto mix = pixel(readBgra8(gpu, c.target()), 640, 50, 50);
  CHECK(mix[0] == doctest::Approx(128).epsilon(0.01)); CHECK(mix[2] == doctest::Approx(128).epsilon(0.01)); CHECK(mix[3] == 255);
}

TEST_CASE("cantos redondos: o canto fica de fora, o centro da aresta fica dentro") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  c.begin(); c.drawRect({100, 100, 200, 100}, parseColor("#FFFFFF"), 18); c.end();
  auto px = readBgra8(gpu, c.target());
  CHECK(pixel(px, 640, 101, 101)[3] == 0); CHECK(pixel(px, 640, 200, 101)[3] == 255);
}

TEST_CASE("corre na gráfica real quando existe") {
  try { auto gpu = GpuDevice::create(false); MESSAGE(narrow(gpu.adapterName())); CHECK_FALSE(gpu.removed()); }
  catch (const std::runtime_error&) { MESSAGE("sem gráfica com Direct3D 11: teste saltado"); }
}

TEST_CASE("a escala cresce em torno do centro do quadro") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  Placement p{310, 170, 20, 20};            // quadrado de 20 px centrado no quadro
  p.scale = 2;                              // passa a 40 px, ainda centrado
  c.begin(); c.drawRect(p, parseColor("#FFFFFF"), 0); c.end();
  auto px = readBgra8(gpu, c.target());
  CHECK(pixel(px, 640, 301, 161)[3] == 255); CHECK(pixel(px, 640, 338, 198)[3] == 255);
  CHECK(pixel(px, 640, 298, 180)[3] == 0);   CHECK(pixel(px, 640, 341, 180)[3] == 0);
}

TEST_CASE("textura premultiplied: desenha-se ao píxel e a opacidade multiplica tudo") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360);
  // 2×1: vermelho opaco, verde a 50% (premultiplied)
  Texture t = makeTexture(gpu, 2, 1, {0, 0, 255, 255, 0, 128, 0, 128});
  c.begin(); c.drawTexture({10, 10, 2, 1}, t); c.drawTexture({20, 10, 2, 1, 0.5f}, t); c.end();
  auto px = readBgra8(gpu, c.target());
  CHECK(pixel(px, 640, 10, 10) == std::array<int,4>{0, 0, 255, 255});
  CHECK(pixel(px, 640, 11, 10) == std::array<int,4>{0, 128, 0, 128});
  CHECK(pixel(px, 640, 20, 10)[2] == doctest::Approx(128).epsilon(0.01)); CHECK(pixel(px, 640, 20, 10)[3] == doctest::Approx(128).epsilon(0.01));
  CHECK(pixel(px, 640, 12, 10)[3] == 0);
}

TEST_CASE("desenhar não aloca memória; guardar e ler um PNG dá os mesmos píxeis") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 64, 64);
  Texture t = makeTexture(gpu, 1, 1, {255, 255, 255, 255});
  c.begin(); c.drawRect({0, 0, 8, 8}, parseColor("#3FC1F2"), 2); c.end();     // primeiro frame fora da contagem
  AllocScope scope;
  for (int i = 0; i < 20; i++) { c.begin(); c.drawRect({0, 0, 32, 32, 0.5f}, parseColor("#3FC1F2"), 4); c.drawTexture({40, 40, 8, 8}, t); c.end(); }
  CHECK(scope.count() == 0);
  auto px = readBgra8(gpu, c.target());
  const auto file = std::filesystem::path(ACTUAL_DIR) / "ida-e-volta.png";
  REQUIRE(savePng(file, px, 64, 64));
  int w = 0, h = 0; auto back = loadPngRaw(file, w, h);
  CHECK(w == 64); CHECK(h == 64); CHECK(back == px);
}

TEST_CASE("tamanhos impossíveis são recusados") {
  auto gpu = GpuDevice::create(true);
  CHECK_THROWS(Compositor(gpu, 0, 100)); CHECK_THROWS(Compositor(gpu, 100, 20000));
}
