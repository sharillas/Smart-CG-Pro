#include <doctest/doctest.h>
#include <smartcg/core/layers.h>
#include <smartcg/render/scene_renderer.h>

#include "render_helpers.h"

using namespace smartcg;

TEST_CASE("o oráculo de exemplo em permanência") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080);
  LayerStack stack; stack.restore(10, exampleScene(), {});
  r.prepare(stack.slots()[9], EXEMPLOS_DIR "/cenas/oraculo-de-exemplo");
  r.render(stack.slots());
  auto px = readBgra8(gpu, r.compositor().target());
  CHECK(pixel(px, 1920, 600, 980) == std::array<int,4>{0x5B, 0x35, 0x12, 255});      // barra
  CHECK(pixel(px, 1920, 126, 900) == std::array<int,4>{0xF2, 0xC1, 0x3F, 255});      // faixa ciano
  CHECK(pixel(px, 1920, 960, 300)[3] == 0);                                           // resto transparente
  CHECK(matchesGolden(px, 1920, 1080, "oraculo-permanencia.png", 3));
}

TEST_CASE("a meio da entrada está mais abaixo e meio transparente; sem preparar não desenha") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080);
  LayerStack stack; stack.take(10, exampleScene(), {});
  r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 600, 980)[3] == 0);     // não preparada
  r.prepare(stack.slots()[9], EXEMPLOS_DIR "/cenas/oraculo-de-exemplo");
  stack.advance(0.2); r.render(stack.slots());
  auto px = readBgra8(gpu, r.compositor().target());
  int alpha = pixel(px, 1920, 600, 985)[3]; CHECK(alpha > 200); CHECK(alpha < 255);   // easeOut a 50% = 87,5%
  CHECK(pixel(px, 1920, 600, 825)[3] == 0);                                           // o topo ainda não chegou
}

TEST_CASE("composição mais pequena do que a cena: ajusta a cena inteira") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 960, 540);
  LayerStack stack; stack.restore(10, exampleScene(), {});
  r.prepare(stack.slots()[9], EXEMPLOS_DIR "/cenas/oraculo-de-exemplo"); r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 960, 300, 490) == std::array<int,4>{0x5B, 0x35, 0x12, 255});
}

TEST_CASE("render estável não aloca") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080);
  LayerStack stack; stack.restore(10, exampleScene(), {});
  r.prepare(stack.slots()[9], EXEMPLOS_DIR "/cenas/oraculo-de-exemplo"); r.render(stack.slots());
  AllocScope scope; for (int i = 0; i < 50; i++) { stack.advance(0.02); r.render(stack.slots()); }
  CHECK(scope.count() == 0);
}

TEST_CASE("mudar um campo muda o texto desenhado, depois de preparar outra vez") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080);
  LayerStack stack; stack.restore(10, exampleScene(), {{"f0", "I"}});
  r.prepare(stack.slots()[9], EXEMPLOS_DIR "/cenas/oraculo-de-exemplo"); r.render(stack.slots());
  auto narrowName = readBgra8(gpu, r.compositor().target());
  CHECK(pixel(narrowName, 1920, 700, 880) == std::array<int,4>{0x5B, 0x35, 0x12, 255});   // "I" não chega aqui: só barra
  stack.update(10, {{"f0", "WWWWWWWWWWWWWWWWWWWW"}});
  r.render(stack.slots());                                                              // revisão nova por preparar: a camada não se desenha
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 600, 980)[3] == 0);
  r.prepare(stack.slots()[9], EXEMPLOS_DIR "/cenas/oraculo-de-exemplo"); r.render(stack.slots());
  auto wideName = readBgra8(gpu, r.compositor().target());
  int changed = 0;
  for (int x = 600; x < 800; x++) changed += pixel(wideName, 1920, x, 880) != pixel(narrowName, 1920, x, 880);
  CHECK(changed > 20);                                                                  // agora há letras brancas nessa linha
}

TEST_CASE("imagens: desenham-se no sítio; uma imagem em falta lança e não estraga o que estava preparado") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080);
  auto withImage = std::make_shared<const Scene>(parseScene(sceneWithNodes(
      R"({"id":"i","kind":"image","file":"meio-transparente.png","x":100,"y":100,"width":40,"height":40},
         {"id":"natural","kind":"image","file":"meio-transparente.png","x":200,"y":100})")));
  LayerStack stack; stack.restore(3, withImage, {});
  r.prepare(stack.slots()[2], DATA_DIR); r.render(stack.slots());
  auto px = readBgra8(gpu, r.compositor().target());
  auto inside = pixel(px, 1920, 120, 120);
  CHECK(inside[3] == 128); CHECK(inside[2] == doctest::Approx(128).epsilon(0.02)); CHECK(inside[0] == 0);
  CHECK(pixel(px, 1920, 141, 120)[3] == 0);
  CHECK(pixel(px, 1920, 202, 102)[3] == 128); CHECK(pixel(px, 1920, 205, 102)[3] == 0);   // sem tamanho: 4×4, o da imagem

  auto broken = std::make_shared<const Scene>(parseScene(sceneWithNodes(R"({"id":"i","kind":"image","file":"falta.png","width":10,"height":10})")));
  stack.restore(4, broken, {});
  CHECK_THROWS_AS(r.prepare(stack.slots()[3], DATA_DIR), ImageError);
  r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 120, 120)[3] == 128);        // a camada 3 continua lá
  r.forget(3); r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 120, 120)[3] == 0);
}
