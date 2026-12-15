#include <doctest/doctest.h>
#include <smartcg/core/scope.h>

#include <algorithm>
#include <stdexcept>
#include <vector>

using namespace smartcg;

namespace {

std::vector<std::uint8_t> solid(int w, int h, int r, int g, int b) {
  std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4);
  for (std::size_t i = 0; i < px.size(); i += 4) {
    px[i] = static_cast<std::uint8_t>(b);
    px[i + 1] = static_cast<std::uint8_t>(g);
    px[i + 2] = static_cast<std::uint8_t>(r);
    px[i + 3] = 255;
  }
  return px;
}

struct Pix {
  int b, g, r;
  int bright() const { return std::max({b, g, r}); }
};

Pix at(const std::vector<std::uint8_t>& image, int w, int x, int y) {
  const std::size_t i = (static_cast<std::size_t>(y) * w + x) * 4;
  return {image[i], image[i + 1], image[i + 2]};
}

// O ponto mais brilhante de uma linha (ignora a escala, que é cinzenta e fraca).
int brightestRow(const std::vector<std::uint8_t>& image, int w, int h, int x) {
  int best = 0, row = -1;
  for (int y = 0; y < h; y++) {
    const Pix p = at(image, w, x, y);
    const int value = p.g + p.r + p.b;
    if (value > best) best = value, row = y;
  }
  return row;
}

}  // namespace

TEST_CASE("os modos dos osciloscópios têm nome") {
  for (ScopeMode m : {ScopeMode::Waveform, ScopeMode::Parade, ScopeMode::Vector}) CHECK(scopeModeFromName(nameOf(m)) == m);
  CHECK_THROWS_AS(scopeModeFromName("histograma"), std::invalid_argument);
}

TEST_CASE("a imagem tem o tamanho pedido, com fundo escuro, e um frame vazio não rebenta") {
  const auto frame = solid(64, 36, 0, 0, 0);
  const auto image = renderScope(frame.data(), 64, 36, ScopeMode::Waveform, 200, 100);
  CHECK(image.size() == 200u * 100u * 4u);
  CHECK(at(image, 200, 150, 40).bright() < 60);
  CHECK(renderScope(nullptr, 0, 0, ScopeMode::Waveform, 200, 100).size() == 200u * 100u * 4u);
}

TEST_CASE("a forma de onda de um cinzento a 50 % é uma linha a meio da altura") {
  const auto frame = solid(64, 36, 128, 128, 128);
  const auto image = renderScope(frame.data(), 64, 36, ScopeMode::Waveform, 200, 101);
  const int row = brightestRow(image, 200, 101, 100);
  CHECK(row >= 48);
  CHECK(row <= 52);
}

TEST_CASE("o branco fica no topo e o preto em baixo") {
  const auto white = renderScope(solid(64, 36, 255, 255, 255).data(), 64, 36, ScopeMode::Waveform, 200, 101);
  const auto black = renderScope(solid(64, 36, 0, 0, 0).data(), 64, 36, ScopeMode::Waveform, 200, 101);
  CHECK(brightestRow(white, 200, 101, 100) <= 3);
  // O preto puro enche a linha de baixo, onde também está a escala: aqui basta estar na parte de baixo.
  CHECK(brightestRow(black, 200, 101, 100) >= 97);
}

TEST_CASE("na parada, o vermelho puro só sobe no painel vermelho") {
  const auto frame = solid(60, 30, 255, 0, 0);
  const auto image = renderScope(frame.data(), 60, 30, ScopeMode::Parade, 300, 101);
  CHECK(brightestRow(image, 300, 101, 50) <= 3);    // painel vermelho: no topo
  CHECK(brightestRow(image, 300, 101, 150) >= 97);  // painel verde: em baixo
  CHECK(brightestRow(image, 300, 101, 250) >= 97);  // painel azul: em baixo
  const Pix top = at(image, 300, 50, brightestRow(image, 300, 101, 50));
  CHECK(top.r > top.g);
  CHECK(top.r > top.b);
}

TEST_CASE("no vectorscópio o vermelho cai para cima, o azul para a direita e o cinzento no centro") {
  auto firstBright = [](const std::vector<std::uint8_t>& image, bool fromTop) {
    for (int i = 0; i < 200; i++) {
      const int y = fromTop ? i : 199 - i;
      for (int x = 0; x < 200; x++)
        if (at(image, 200, x, y).bright() > 200) return std::pair{x, y};
    }
    return std::pair{-1, -1};
  };
  const auto red = renderScope(solid(32, 32, 255, 0, 0).data(), 32, 32, ScopeMode::Vector, 200, 200);
  const auto [redX, redY] = firstBright(red, true);
  CHECK(redY >= 0);
  CHECK(redY < 40);  // perto do topo
  CHECK(redX < 100);  // um pouco à esquerda do centro (Cb negativo)

  const auto blue = renderScope(solid(32, 32, 0, 0, 255).data(), 32, 32, ScopeMode::Vector, 200, 200);
  int rightmost = -1;
  for (int y = 0; y < 200; y++)
    for (int x = 0; x < 200; x++)
      if (at(blue, 200, x, y).bright() > 200) rightmost = std::max(rightmost, x);
  CHECK(rightmost > 170);

  const auto grey = renderScope(solid(32, 32, 128, 128, 128).data(), 32, 32, ScopeMode::Vector, 200, 200);
  CHECK(at(grey, 200, 100, 100).bright() > 200);
}
