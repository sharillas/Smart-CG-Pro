#include <doctest/doctest.h>
#include <smartcg/core/yuv.h>

#include <cstdint>
#include <vector>

using namespace smartcg;

TEST_CASE("yuv: a reducção depende da largura da entrada") {
  CHECK(inputStep(1920, 960) == 2);
  CHECK(inputStep(3840, 960) == 4);
  CHECK(inputStep(1280, 960) == 2);
  CHECK(inputStep(720, 960) == 1);
  CHECK(inputStep(0, 960) == 1);
}

TEST_CASE("yuv: preto, branco e cinzento legais ficam em 0, 255 e meio") {
  // Dois píxeis por grupo: Cb Y0 Cr Y1.
  const std::uint8_t src[8] = {128, 16, 128, 235, 128, 126, 128, 126};
  std::uint8_t out[16];
  uyvyToBgra(src, 8, 4, 1, 1, true, out);
  CHECK(out[0] == 0);  CHECK(out[1] == 0);  CHECK(out[2] == 0);  CHECK(out[3] == 255);
  CHECK(out[4] == 255); CHECK(out[5] == 255); CHECK(out[6] == 255);
  CHECK(out[8] == doctest::Approx(128).epsilon(0.02)); CHECK(out[9] == out[8]); CHECK(out[10] == out[8]);
}

TEST_CASE("yuv: o vermelho legal em Rec. 709 e em Rec. 601 dá vermelho, e as duas normas não dão o mesmo") {
  const std::uint8_t src[4] = {102, 63, 240, 63};  // Cb 102 Y 63 Cr 240 (vermelho 709)
  std::uint8_t a[8], b[8];
  uyvyToBgra(src, 4, 2, 1, 1, true, a);
  uyvyToBgra(src, 4, 2, 1, 1, false, b);
  CHECK(a[2] > 240); CHECK(a[1] < 20); CHECK(a[0] < 20);
  CHECK(b[2] != a[2]);
}

TEST_CASE("yuv: com step 2 sai um píxel em cada dois, uma linha em cada duas, e o tamanho é metade") {
  // 4×2 em UYVY: linha 0 = preto, branco, preto, branco; linha 1 = tudo cinzento.
  std::vector<std::uint8_t> src = {128, 16, 128, 235, 128, 16, 128, 235,
                                   128, 126, 128, 126, 128, 126, 128, 126};
  std::vector<std::uint8_t> out(2 * 1 * 4);
  uyvyToBgra(src.data(), 8, 4, 2, 2, true, out.data());
  CHECK(out[0] == 0);    // o píxel 0 (preto)
  CHECK(out[4] == 0);    // o píxel 2 (preto): o branco, o 1 e o 3, saltou
  CHECK(out[3] == 255);
}
