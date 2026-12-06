#include <doctest/doctest.h>
#include <smartcg/render/image_loader.h>
#include <smartcg/render/strings.h>

#include "render_helpers.h"

using namespace smartcg;

TEST_CASE("PNG com transparência fica premultiplied; ficheiro em falta ou estragado dá ImageError") {
  auto gpu = GpuDevice::create(true);
  auto t = loadImage(gpu, DATA_DIR "/meio-transparente.png");      // 4×4, vermelho com alfa 128
  auto px = readBgra8(gpu, t.tex.Get());
  CHECK(px[3] == 128); CHECK(px[2] == doctest::Approx(128).epsilon(0.02)); CHECK(px[0] == 0);
  CHECK_THROWS_AS(loadImage(gpu, DATA_DIR "/nao-existe.png"), ImageError);
  CHECK_THROWS_AS(loadImage(gpu, __FILE__), ImageError);
}

TEST_CASE("JPEG abre opaco e com o tamanho certo") {
  auto gpu = GpuDevice::create(true);
  auto t = loadImage(gpu, DATA_DIR "/opaco.jpg");                  // 16×16, ciano #3FC1F2
  CHECK(t.width == 16); CHECK(t.height == 16);
  auto p = pixel(readBgra8(gpu, t.tex.Get()), 16, 8, 8);
  CHECK(p[3] == 255); CHECK(p[0] == doctest::Approx(0xF2).epsilon(0.03)); CHECK(p[2] == doctest::Approx(0x3F).epsilon(0.08));
}

TEST_CASE("decodeImage valida sem tocar na gráfica, e narrow desfaz widen") {
  auto pixels = decodeImage(DATA_DIR "/meio-transparente.png");
  CHECK(pixels.width == 4); CHECK(pixels.height == 4); CHECK(pixels.bgra.size() == 64);
  CHECK_THROWS_WITH_AS(decodeImage(DATA_DIR "/falta.png"), doctest::Contains("falta.png"), ImageError);
  CHECK(narrow(widen("Ação")) == "Ação");
}
