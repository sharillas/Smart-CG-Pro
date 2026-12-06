#include <doctest/doctest.h>
#include <smartcg/render/text_renderer.h>

#include "render_helpers.h"

using namespace smartcg;

TEST_CASE("texto branco: cobertura dentro das letras, transparente fora, sem franjas de cor") {
  auto gpu = GpuDevice::create(true); TextRenderer text(gpu);
  auto t = text.render(L"Maria Antónia Lopes", {L"Arial", 64, 700});
  CHECK(t.texture.width > 400); CHECK(t.texture.width < 900); CHECK(t.texture.height > 60); CHECK(t.texture.height < 110);
  auto px = readBgra8(gpu, t.texture.tex.Get());
  int opaque = 0, colored = 0;
  for (std::size_t i = 0; i < px.size(); i += 4) { opaque += px[i + 3] == 255; colored += !(px[i] == px[i + 1] && px[i + 1] == px[i + 2]); }
  CHECK(opaque > 2000); CHECK(colored == 0);                 // tons de cinzento, nunca sub-píxel de cor
  CHECK(matchesGolden(px, t.texture.width, t.texture.height, "texto-nome.png", /*tolerância por canal*/ 3));
}

TEST_CASE("âncoras por alinhamento") {
  auto gpu = GpuDevice::create(true); TextRenderer text(gpu);
  auto left = text.render(L"Cargo", {L"Arial", 36, 400, {1,1,1,1}, TextAlign::Left});
  auto center = text.render(L"Cargo", {L"Arial", 36, 400, {1,1,1,1}, TextAlign::Center});
  auto right = text.render(L"Cargo", {L"Arial", 36, 400, {1,1,1,1}, TextAlign::Right});
  CHECK(left.originX == doctest::Approx(0).epsilon(0.5));
  CHECK(center.originX == doctest::Approx(center.texture.width / 2.0).epsilon(0.02));
  CHECK(right.originX == doctest::Approx(right.texture.width).epsilon(0.02));
}

TEST_CASE("texto extremo não falha nem passa do tamanho máximo") {
  auto gpu = GpuDevice::create(true); TextRenderer text(gpu);
  std::wstring longText(500, L'W');
  auto big = text.render(longText, {L"Arial", 200, 700});
  CHECK(big.texture.width <= TextRenderer::kMaxSide); CHECK(big.texture.height <= TextRenderer::kMaxSide);
  CHECK_NOTHROW(text.render(L"مرحبا 你好 😀 Olá", {L"Arial", 48, 400}));
  CHECK_NOTHROW(text.render(L"", {}));
  CHECK_NOTHROW(text.render(L"Texto", {L"Fonte Que Não Existe", 48, 400}));    // cai na fonte por omissão
}

TEST_CASE("a cor do texto sai premultiplied e o tamanho acompanha o corpo da letra") {
  auto gpu = GpuDevice::create(true); TextRenderer text(gpu);
  auto red = text.render(L"IIII", {L"Arial", 80, 700, parseColor("#FF0000")});
  auto px = readBgra8(gpu, red.texture.tex.Get());
  int solid = 0;
  for (std::size_t i = 0; i < px.size(); i += 4) {
    CHECK_FALSE(px[i] != 0); CHECK_FALSE(px[i + 1] != 0);   // sem azul nem verde
    CHECK(px[i + 2] == px[i + 3]);                          // vermelho = alfa (premultiplied)
    solid += px[i + 3] == 255;
  }
  CHECK(solid > 500);
  auto body36 = text.render(L"Cargo", {L"Arial", 36, 400}), body72 = text.render(L"Cargo", {L"Arial", 72, 400});
  CHECK(body72.texture.width == doctest::Approx(body36.texture.width * 2).epsilon(0.05));
}

TEST_CASE("widen converte UTF-8 e não rebenta com bytes inválidos") {
  CHECK(widen("João Ferreira") == L"João Ferreira"); CHECK(widen("").empty());
  CHECK_NOTHROW(widen("\xff\xfe mau"));
}
