#include <doctest/doctest.h>

#include <array>
#include <filesystem>

#include "svg_decoder.h"

using namespace smartcg;

namespace {

const std::filesystem::path kData = std::filesystem::path(ENGINE_TEST_DATA);

// O píxel (x, y) como {B, G, R, A}.
std::array<int, 4> pixel(const ImagePixels& image, int x, int y) {
  const std::uint8_t* p = image.bgra.data() + (static_cast<std::size_t>(y) * image.width + x) * 4;
  return {p[0], p[1], p[2], p[3]};
}

bool closeTo(const std::array<int, 4>& a, const std::array<int, 4>& b, int tolerance = 2) {
  for (int i = 0; i < 4; i++)
    if (a[i] - b[i] > tolerance || b[i] - a[i] > tolerance) return false;
  return true;
}

// O motivo com que um SVG é recusado; vazio se for aceite.
std::string refusal(const char* file, int width = 0, int height = 0) {
  try {
    (void)decodeSvg(kData / file, width, height);
  } catch (const ImageError& e) {
    return e.what();
  }
  return {};
}

bool contains(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST_CASE("um SVG sem tamanho pedido fica com o que o ficheiro diz, com as cores e a transparência certas") {
  const ImagePixels image = decodeSvg(kData / "quadrado.svg", 0, 0);
  REQUIRE(image.width == 100); REQUIRE(image.height == 50);
  REQUIRE(image.bgra.size() == 100u * 50u * 4u);
  CHECK(closeTo(pixel(image, 25, 25), {0x2B, 0x30, 0xC4, 255}));            // o quadrado, pela classe do <style>: #C4302B
  CHECK(closeTo(pixel(image, 75, 25), {0x5B / 2, 0x35 / 2, 0x12 / 2, 128}));  // o círculo a 50 %: premultiplied
  CHECK(closeTo(pixel(image, 99, 0), {0, 0, 0, 0}));                        // fora de tudo: transparente
}

TEST_CASE("um SVG desenha-se no tamanho pedido, esticado como uma imagem") {
  const ImagePixels big = decodeSvg(kData / "quadrado.svg", 400, 200);
  REQUIRE(big.width == 400); REQUIRE(big.height == 200);
  CHECK(closeTo(pixel(big, 100, 100), {0x2B, 0x30, 0xC4, 255}));
  CHECK(closeTo(pixel(big, 199, 100), {0x2B, 0x30, 0xC4, 255}));            // a aresta do quadrado continua em 50 % da largura
  CHECK(closeTo(pixel(big, 202, 10), {0, 0, 0, 0}));
  const ImagePixels squashed = decodeSvg(kData / "quadrado.svg", 100, 10);
  CHECK(squashed.height == 10);
  CHECK(closeTo(pixel(squashed, 25, 5), {0x2B, 0x30, 0xC4, 255}));
}

TEST_CASE("um SVG só com viewBox tem o tamanho do viewBox") {
  const ImagePixels image = decodeSvg(kData / "sem-tamanho.svg", 0, 0);
  CHECK(image.width == 200); CHECK(image.height == 80);
  CHECK(closeTo(pixel(image, 100, 40), {0, 255, 0, 255}));
}

TEST_CASE("um SVG com texto é recusado, a dizer que o texto tem de vir em contornos") {
  CHECK(contains(refusal("com-texto.svg"), "converta o texto em contornos"));
  CHECK(contains(refusal("com-texto.svg"), "com-texto.svg"));            // diz de que ficheiro fala
}

TEST_CASE("um SVG que não existe, partido ou grande demais é recusado com ImageError") {
  CHECK(contains(refusal("nao-existe.svg"), "não encontro"));
  CHECK_FALSE(refusal("partido.svg").empty());
  CHECK(contains(refusal("quadrado.svg", 20000, 100), "16384"));
  CHECK(refusal("quadrado.svg").empty());
}

TEST_CASE("um SVG com milhões de píxeis a mais é recusado em vez de gastar a memória") {
  // 16000 x 16000 cabe nos 16384 de lado, mas são 256 milhões de píxeis (1 GiB).
  CHECK(contains(refusal("quadrado.svg", 16000, 16000), "grande demais"));
  // UHD a 2x ainda passa.
  CHECK(refusal("quadrado.svg", 7680, 4320).empty());
}
