#include <doctest/doctest.h>
#include <smartcg/render/output_pass.h>
#include <cstdlib>
#include <string>

#include "render_helpers.h"

using namespace smartcg;

TEST_CASE("fill, fill straight e key de um branco a 50%") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360); OutputPass pass(gpu);
  c.begin(); c.drawRect({0, 0, 320, 360, 0.5f}, parseColor("#FFFFFF"), 0); c.end();
  auto at = [&](OutputContent content, int x) { return pixel(renderTo(gpu, pass, c, 640, 360, content), 640, x, 180); };
  CHECK(at(OutputContent::Fill, 100)[2] == doctest::Approx(128).epsilon(0.01));  CHECK(at(OutputContent::Fill, 500) == std::array<int,4>{0, 0, 0, 255});
  CHECK(at(OutputContent::FillStraight, 100)[2] == 255);                         CHECK(at(OutputContent::FillStraight, 500)[2] == 0);
  CHECK(at(OutputContent::Key, 100)[1] == doctest::Approx(128).epsilon(0.01));   CHECK(at(OutputContent::Key, 500)[1] == 0);
  CHECK(at(OutputContent::Preview, 500)[3] == 255); CHECK(at(OutputContent::Preview, 500)[1] > 0);   // xadrez
}

TEST_CASE("alvo com outra proporção: ajusta sem deformar") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360); OutputPass pass(gpu);
  c.begin(); c.drawRect({0, 0, 640, 360}, parseColor("#FFFFFF"), 0); c.end();
  auto px = renderTo(gpu, pass, c, 640, 480, OutputContent::Key);      // 4:3: barras em cima e em baixo
  CHECK(pixel(px, 640, 320, 240)[1] == 255); CHECK(pixel(px, 640, 320, 20)[1] == 0);
}

TEST_CASE("nomes") { CHECK(contentFromName("key") == OutputContent::Key); CHECK_THROWS(contentFromName("chave")); }

TEST_CASE("os nomes vão e voltam, e o key é sempre opaco") {
  for (auto content : {OutputContent::Fill, OutputContent::FillStraight, OutputContent::Key, OutputContent::Preview})
    CHECK(contentFromName(nameOf(content)) == content);
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360); OutputPass pass(gpu);
  c.begin(); c.drawRect({0, 0, 320, 360}, parseColor("#12355B"), 0); c.end();
  auto key = renderTo(gpu, pass, c, 640, 360, OutputContent::Key);
  CHECK(pixel(key, 640, 100, 180) == std::array<int,4>{255, 255, 255, 255});     // opaco no grafismo: branco
  CHECK(pixel(key, 640, 500, 180) == std::array<int,4>{0, 0, 0, 255});           // vazio: preto
  auto fill = renderTo(gpu, pass, c, 640, 360, OutputContent::Fill);
  CHECK(pixel(fill, 640, 100, 180) == std::array<int,4>{0x5B, 0x35, 0x12, 255});
}

TEST_CASE("antevisão: grafismo opaco tapa o xadrez; saída mais pequena reduz a imagem inteira; repetir não aloca") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360); OutputPass pass(gpu);
  c.begin(); c.drawRect({0, 0, 320, 360}, parseColor("#3FC1F2"), 0); c.end();
  auto reduced = renderTo(gpu, pass, c, 320, 180, OutputContent::Preview);
  CHECK(pixel(reduced, 320, 50, 90) == std::array<int,4>{0xF2, 0xC1, 0x3F, 255});
  CHECK(pixel(reduced, 320, 250, 90)[2] < 0x50);                                    // xadrez escuro
  D3D11_TEXTURE2D_DESC desc{}; desc.Width = 320; desc.Height = 180; desc.MipLevels = 1; desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; desc.SampleDesc.Count = 1; desc.BindFlags = D3D11_BIND_RENDER_TARGET;
  Microsoft::WRL::ComPtr<ID3D11Texture2D> target; Microsoft::WRL::ComPtr<ID3D11RenderTargetView> view;
  REQUIRE(SUCCEEDED(gpu.device()->CreateTexture2D(&desc, nullptr, &target)));
  REQUIRE(SUCCEEDED(gpu.device()->CreateRenderTargetView(target.Get(), nullptr, &view)));
  pass.render(c.result(), view.Get(), 320, 180, OutputContent::Fill);
  AllocScope scope;
  for (int i = 0; i < 20; i++) pass.render(c.result(), view.Get(), 320, 180, OutputContent::Key);
  CHECK(scope.count() == 0);
}

TEST_CASE("sobre o vídeo da entrada: o grafismo opaco tapa-o, o vazio deixa-o ver, e o meio-transparente mistura") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360), video(gpu, 640, 360); OutputPass pass(gpu);
  video.begin(); video.drawRect({0, 0, 640, 360}, parseColor("#0000FF"), 0); video.end();   // a entrada: azul
  c.begin(); c.drawRect({0, 0, 160, 360}, parseColor("#FF0000"), 0); c.drawRect({160, 0, 160, 360, 0.5f}, parseColor("#FF0000"), 0); c.end();
  auto out = renderOverVideoTo(gpu, pass, c, video, 640, 360);
  CHECK(pixel(out, 640, 80, 180) == std::array<int,4>{0, 0, 255, 255});         // opaco: só vermelho (B, G, R, A)
  CHECK(pixel(out, 640, 560, 180) == std::array<int,4>{255, 0, 0, 255});        // vazio: o vídeo (azul)
  const auto mixed = pixel(out, 640, 240, 180);                                  // 50% vermelho premultiplied + 50% do azul
  CHECK(mixed[0] == doctest::Approx(128).epsilon(0.02)); CHECK(mixed[2] == doctest::Approx(128).epsilon(0.02)); CHECK(mixed[3] == 255);
}

TEST_CASE("fill+key: cor premultiplied e alfa no mesmo frame; fora do grafismo é transparente") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360); OutputPass pass(gpu);
  c.begin(); c.drawRect({0, 0, 320, 360, 0.5f}, parseColor("#FF0000"), 0); c.end();
  auto out = renderTo(gpu, pass, c, 640, 360, OutputContent::FillKey);
  const auto inside = pixel(out, 640, 100, 180);
  CHECK(inside[0] == 0); CHECK(inside[1] == 0);
  CHECK(inside[2] == doctest::Approx(128).epsilon(0.01)); CHECK(inside[3] == doctest::Approx(128).epsilon(0.01));
  CHECK(pixel(out, 640, 500, 180) == std::array<int,4>{0, 0, 0, 0});
}

TEST_CASE("fill+key-straight: a cor vem por multiplicar, o alfa é o mesmo") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360); OutputPass pass(gpu);
  c.begin(); c.drawRect({0, 0, 320, 360, 0.5f}, parseColor("#FF0000"), 0); c.end();
  auto out = renderTo(gpu, pass, c, 640, 360, OutputContent::FillKeyStraight);
  const auto inside = pixel(out, 640, 100, 180);
  CHECK(inside[0] == 0); CHECK(inside[2] == 255); CHECK(inside[3] == doctest::Approx(128).epsilon(0.01));
  CHECK(pixel(out, 640, 500, 180) == std::array<int,4>{0, 0, 0, 0});
}

TEST_CASE("fill+key com outra proporção: as barras ficam transparentes, não pretas opacas") {
  auto gpu = GpuDevice::create(true); Compositor c(gpu, 640, 360); OutputPass pass(gpu);
  c.begin(); c.drawRect({0, 0, 640, 360}, parseColor("#FFFFFF"), 0); c.end();
  auto out = renderTo(gpu, pass, c, 640, 480, OutputContent::FillKey);
  CHECK(pixel(out, 640, 320, 240) == std::array<int,4>{255, 255, 255, 255});
  CHECK(pixel(out, 640, 320, 20) == std::array<int,4>{0, 0, 0, 0});
}

TEST_CASE("os nomes novos") {
  CHECK(contentFromName("fill+key") == OutputContent::FillKey);
  CHECK(contentFromName("fill+key-straight") == OutputContent::FillKeyStraight);
  CHECK(nameOf(OutputContent::FillKey) == "fill+key");
  CHECK(nameOf(OutputContent::FillKeyStraight) == "fill+key-straight");
}

// A cor do sinal: o shader tem de dar o mesmo que a referência em C++ (smartcg::convertSignal), com a folga do 8 bits.
namespace {
void checkColor(const char* hex, ColorSpace space, SignalRange range, OutputContent content = OutputContent::Fill) {
  auto gpu = GpuDevice::create(true);
  Compositor c(gpu, 64, 36);
  OutputPass pass(gpu);
  const auto color = parseColor(hex);
  c.begin();
  c.drawRect({0, 0, 64, 36}, color, 0);
  c.end();
  const auto out = pixel(renderTo(gpu, pass, c, 64, 36, content, OutputColor{space, range}), 64, 32, 18);
  const Rgb expected = convertSignal({static_cast<float>(std::strtol(std::string(hex + 1, 2).c_str(), nullptr, 16)) / 255.0f,
                                      static_cast<float>(std::strtol(std::string(hex + 3, 2).c_str(), nullptr, 16)) / 255.0f,
                                      static_cast<float>(std::strtol(std::string(hex + 5, 2).c_str(), nullptr, 16)) / 255.0f},
                                     space, range);
  INFO(hex << " " << nameOf(space) << " " << nameOf(range));
  CHECK(out[2] == doctest::Approx(expected.r * 255.0f).epsilon(0.015));
  CHECK(out[1] == doctest::Approx(expected.g * 255.0f).epsilon(0.015));
  CHECK(out[0] == doctest::Approx(expected.b * 255.0f).epsilon(0.015));
  CHECK(out[3] == 255);
}
}  // namespace

TEST_CASE("o shader de saída dá a cor da referência em todas as normas") {
  for (ColorSpace space : {ColorSpace::Rec709, ColorSpace::Rec2020, ColorSpace::Hlg, ColorSpace::Pq})
    for (const char* hex : {"#FFFFFF", "#808080", "#FF0000", "#12355B", "#3FC1F2", "#000000"}) checkColor(hex, space, SignalRange::Full);
}

TEST_CASE("a gama legal põe o preto em 16 e o branco em 235, também no straight") {
  checkColor("#000000", ColorSpace::Rec709, SignalRange::Legal);
  checkColor("#FFFFFF", ColorSpace::Rec709, SignalRange::Legal);
  checkColor("#12355B", ColorSpace::Pq, SignalRange::Legal);
  checkColor("#FFFFFF", ColorSpace::Rec709, SignalRange::Legal, OutputContent::FillStraight);
  auto gpu = GpuDevice::create(true);
  Compositor c(gpu, 64, 36);
  OutputPass pass(gpu);
  c.begin();
  c.drawRect({0, 0, 32, 36}, parseColor("#FFFFFF"), 0);
  c.end();
  const auto key = renderTo(gpu, pass, c, 64, 36, OutputContent::Key, OutputColor{ColorSpace::Pq, SignalRange::Legal});
  CHECK(pixel(key, 64, 10, 18)[1] == 235);  // o key leva só a gama, nunca a norma de cor
  CHECK(pixel(key, 64, 50, 18)[1] == 16);
}

TEST_CASE("a norma de cor não mexe no alfa do fill+key nem no xadrez da antevisão") {
  auto gpu = GpuDevice::create(true);
  Compositor c(gpu, 64, 36);
  OutputPass pass(gpu);
  c.begin();
  c.drawRect({0, 0, 32, 36, 0.5f}, parseColor("#FFFFFF"), 0);
  c.end();
  const auto fillKey = pixel(renderTo(gpu, pass, c, 64, 36, OutputContent::FillKeyStraight, OutputColor{ColorSpace::Pq, SignalRange::Full}), 64, 10, 18);
  CHECK(fillKey[3] == doctest::Approx(128).epsilon(0.02));
  CHECK(fillKey[2] == doctest::Approx(148).epsilon(0.02));  // 58 % do sinal
  const auto plain = pixel(renderTo(gpu, pass, c, 64, 36, OutputContent::Preview), 64, 50, 18);
  const auto hdr = pixel(renderTo(gpu, pass, c, 64, 36, OutputContent::Preview, OutputColor{ColorSpace::Pq, SignalRange::Legal}), 64, 50, 18);
  CHECK(plain == hdr);
}
