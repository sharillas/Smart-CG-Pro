#include <doctest/doctest.h>
#include <smartcg/render/text_rasterizer.h>

#include "render_helpers.h"

using namespace smartcg;

TEST_CASE("o texto desenha-se sem placa gráfica") {
  TextRasterizer text; TextPixels p = text.rasterize(L"Olá", TextStyle{});
  CHECK(p.width > 0); CHECK(p.height > 0);
  CHECK(p.bgra.size() == static_cast<std::size_t>(p.width) * static_cast<std::size_t>(p.height) * 4);
}

TEST_CASE("texto branco: cobertura dentro das letras, transparente fora, sem franjas de cor") {
  TextRasterizer text;
  auto t = text.rasterize(L"Maria Antónia Lopes", {L"Arial", 64, 700});
  CHECK(t.width > 400); CHECK(t.width < 900); CHECK(t.height > 60); CHECK(t.height < 110);
  const auto& px = t.bgra;
  int opaque = 0, colored = 0;
  for (std::size_t i = 0; i < px.size(); i += 4) { opaque += px[i + 3] == 255; colored += !(px[i] == px[i + 1] && px[i + 1] == px[i + 2]); }
  CHECK(opaque > 2000); CHECK(colored == 0);                 // tons de cinzento, nunca sub-píxel de cor
  CHECK(matchesGolden(px, t.width, t.height, "texto-nome.png", /*tolerância por canal*/ 3));
}

TEST_CASE("âncoras por alinhamento") {
  TextRasterizer text;
  auto left = text.rasterize(L"Cargo", {L"Arial", 36, 400, {1,1,1,1}, TextAlign::Left});
  auto center = text.rasterize(L"Cargo", {L"Arial", 36, 400, {1,1,1,1}, TextAlign::Center});
  auto right = text.rasterize(L"Cargo", {L"Arial", 36, 400, {1,1,1,1}, TextAlign::Right});
  CHECK(left.originX == doctest::Approx(0).epsilon(0.5));
  CHECK(center.originX == doctest::Approx(center.width / 2.0).epsilon(0.02));
  CHECK(right.originX == doctest::Approx(right.width).epsilon(0.02));
}

TEST_CASE("texto extremo não falha nem passa do tamanho máximo") {
  TextRasterizer text;
  std::wstring longText(500, L'W');
  auto big = text.rasterize(longText, {L"Arial", 200, 700});
  CHECK(big.width <= TextRasterizer::kMaxSide); CHECK(big.height <= TextRasterizer::kMaxSide);
  CHECK(big.bgra.size() == static_cast<std::size_t>(big.width) * static_cast<std::size_t>(big.height) * 4);
  CHECK_NOTHROW(text.rasterize(L"مرحبا 你好 😀 Olá", {L"Arial", 48, 400}));
  CHECK_NOTHROW(text.rasterize(L"", {}));
  CHECK_NOTHROW(text.rasterize(L"Texto", {L"Fonte Que Não Existe", 48, 400}));    // cai na fonte por omissão
}

TEST_CASE("a cor do texto sai premultiplied e o tamanho acompanha o corpo da letra") {
  TextRasterizer text;
  auto red = text.rasterize(L"IIII", {L"Arial", 80, 700, parseColor("#FF0000")});
  const auto& px = red.bgra;
  int solid = 0;
  for (std::size_t i = 0; i < px.size(); i += 4) {
    CHECK_FALSE(px[i] != 0); CHECK_FALSE(px[i + 1] != 0);   // sem azul nem verde
    CHECK(px[i + 2] == px[i + 3]);                          // vermelho = alfa (premultiplied)
    solid += px[i + 3] == 255;
  }
  CHECK(solid > 500);
  auto body36 = text.rasterize(L"Cargo", {L"Arial", 36, 400}), body72 = text.rasterize(L"Cargo", {L"Arial", 72, 400});
  CHECK(body72.width == doctest::Approx(body36.width * 2).epsilon(0.05));
}

TEST_CASE("widen converte UTF-8 e não rebenta com bytes inválidos") {
  CHECK(widen("João Ferreira") == L"João Ferreira"); CHECK(widen("").empty());
  CHECK_NOTHROW(widen("\xff\xfe mau"));
}
