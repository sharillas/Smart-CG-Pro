#include <doctest/doctest.h>
#include <smartcg/render/frame_readback.h>

#include "render_helpers.h"

using namespace smartcg;

namespace {

// Pinta o alvo todo com esta cor (bytes B, G, R, A).
void paint(GpuDevice& gpu, FrameReadback& rb, int b, int g, int r, int a) {
  const float color[4] = {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
  gpu.context()->ClearRenderTargetView(rb.target(), color);
}

}  // namespace

TEST_CASE("leitura por campos: só toca nas linhas pedidas e respeita o passo de linha do destino") {
  auto gpu = GpuDevice::create(true); FrameReadback rb(gpu, 8, 4);
  CHECK(rb.width() == 8); CHECK(rb.height() == 4);
  paint(gpu, rb, 10, 20, 30, 40);
  std::vector<std::uint8_t> dst(4 * 40, 0xEE);                       // 4 linhas com passo 40 (32 de imagem + 8 de folga)
  REQUIRE(rb.read(dst.data(), 40, 0));
  CHECK(dst[0] == 10); CHECK(dst[1] == 20); CHECK(dst[2] == 30); CHECK(dst[3] == 40);
  CHECK(dst[40] == 0xEE); CHECK(dst[80] == 10); CHECK(dst[120] == 0xEE);
  CHECK(dst[32] == 0xEE);                                             // a folga da linha não é tocada
  paint(gpu, rb, 1, 2, 3, 4);
  REQUIRE(rb.read(dst.data(), 40, 1));
  CHECK(dst[40] == 1); CHECK(dst[40 + 3] == 4); CHECK(dst[120] == 1);
  CHECK(dst[0] == 10); CHECK(dst[80] == 10);                          // o primeiro campo ficou como estava
}

TEST_CASE("leitura do frame inteiro, repetida, não aloca memória") {
  auto gpu = GpuDevice::create(true); FrameReadback rb(gpu, 64, 36);
  paint(gpu, rb, 5, 6, 7, 8);
  std::vector<std::uint8_t> dst(64 * 36 * 4, 0);
  REQUIRE(rb.read(dst.data(), 64 * 4, -1));                           // aquece
  CHECK(dst[0] == 5); CHECK(dst[dst.size() - 1] == 8);
  AllocScope scope;
  for (int i = 0; i < 10; i++) REQUIRE(rb.read(dst.data(), 64 * 4, -1));
  CHECK(scope.count() == 0);
}

TEST_CASE("tamanho impossível lança") {
  auto gpu = GpuDevice::create(true);
  CHECK_THROWS(FrameReadback(gpu, 0, 10));
  CHECK_THROWS(FrameReadback(gpu, 10, -1));
}
