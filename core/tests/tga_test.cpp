#include <doctest/doctest.h>

#include <smartcg/core/tga.h>

#include <cstdint>
#include <vector>

using namespace smartcg;

namespace {
std::vector<std::uint8_t> header(int type, int w, int h, int bpp, int descriptor) {
  std::vector<std::uint8_t> v(18, 0);
  v[2] = static_cast<std::uint8_t>(type);
  v[12] = static_cast<std::uint8_t>(w); v[13] = static_cast<std::uint8_t>(w >> 8);
  v[14] = static_cast<std::uint8_t>(h); v[15] = static_cast<std::uint8_t>(h >> 8);
  v[16] = static_cast<std::uint8_t>(bpp);
  v[17] = static_cast<std::uint8_t>(descriptor);
  return v;
}
}  // namespace

TEST_CASE("tga: 32 bits sem compressão, origem em baixo, sai de cima para baixo") {
  std::vector<std::uint8_t> f = header(2, 2, 2, 32, 8);
  // A linha de baixo vem primeiro: azul, verde. Depois a de cima: vermelho, branco meio transparente.
  const std::uint8_t px[] = {255, 0, 0, 255,  0, 255, 0, 255,  0, 0, 255, 255,  255, 255, 255, 128};
  f.insert(f.end(), px, px + sizeof px);
  const VideoFrame v = decodeTga(f.data(), f.size());
  REQUIRE(v.width == 2); REQUIRE(v.height == 2);
  CHECK(v.format == PixelFormat::Bgra8); CHECK(v.straightAlpha);
  REQUIRE(v.data.size() == 16);
  CHECK(v.data[2] == 255);                            // cima-esquerda: vermelho (R no byte 2)
  CHECK(v.data[4] == 255); CHECK(v.data[7] == 128);   // cima-direita: branco com alfa 128
  CHECK(v.data[8] == 255);                            // baixo-esquerda: azul (B no byte 0)
  CHECK(v.data[13] == 255);                           // baixo-direita: verde
}

TEST_CASE("tga: 24 bits com RLE e origem em cima") {
  std::vector<std::uint8_t> f = header(10, 3, 1, 24, 0x20);
  f.push_back(0x82);                                    // repete 3 vezes
  f.insert(f.end(), {10, 20, 30});
  const VideoFrame v = decodeTga(f.data(), f.size());
  REQUIRE(v.width == 3); REQUIRE(v.height == 1); REQUIRE(v.data.size() == 12);
  for (int i = 0; i < 3; i++) {
    CHECK(v.data[i * 4] == 10); CHECK(v.data[i * 4 + 1] == 20); CHECK(v.data[i * 4 + 2] == 30); CHECK(v.data[i * 4 + 3] == 255);
  }
  // Um pacote cru (1 pixel) a seguir a um repetido
  std::vector<std::uint8_t> g = header(10, 3, 1, 24, 0x20);
  g.push_back(0x81); g.insert(g.end(), {1, 2, 3});
  g.push_back(0x00); g.insert(g.end(), {4, 5, 6});
  const VideoFrame w = decodeTga(g.data(), g.size());
  CHECK(w.data[0] == 1); CHECK(w.data[4] == 1); CHECK(w.data[8] == 4); CHECK(w.data[10] == 6);
}

TEST_CASE("tga: cinzento de 8 bits") {
  std::vector<std::uint8_t> f = header(3, 2, 1, 8, 0x20);
  f.insert(f.end(), {0, 200});
  const VideoFrame v = decodeTga(f.data(), f.size());
  CHECK(v.data[0] == 0); CHECK(v.data[3] == 255);
  CHECK(v.data[4] == 200); CHECK(v.data[5] == 200); CHECK(v.data[6] == 200); CHECK(v.data[7] == 255);
}

TEST_CASE("tga: recusa o que não lê") {
  const auto fails = [](const std::vector<std::uint8_t>& in) {
    try { decodeTga(in.data(), in.size()); } catch (const MediaError&) { return true; }
    return false;
  };
  CHECK(fails({}));
  CHECK(fails(header(1, 1, 1, 8, 0)));                       // com paleta
  CHECK(fails(header(2, 0, 4, 32, 0)));                      // sem tamanho
  CHECK(fails(header(2, 70000 & 0xFFFF, 1, 32, 0)) == true); // sem dados
  std::vector<std::uint8_t> shortData = header(2, 4, 4, 32, 0);
  CHECK(fails(shortData));                                   // faltam píxeis
  CHECK(fails(header(2, 1, 1, 15, 0)));                      // 15 bits não
}
