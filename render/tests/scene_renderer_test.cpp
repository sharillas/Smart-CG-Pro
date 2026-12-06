#include <doctest/doctest.h>
#include <smartcg/core/layers.h>
#include <smartcg/render/layer_preparer.h>
#include <smartcg/render/scene_renderer.h>

#include "render_helpers.h"

using namespace smartcg;

namespace {
const std::filesystem::path kExampleDir = std::filesystem::path(EXEMPLOS_DIR) / "cenas" / "oraculo-de-exemplo";
}

TEST_CASE("o oráculo de exemplo em permanência") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080); LayerPreparer prep(gpu);
  LayerStack stack; stack.restore(10, exampleScene(), {}, prep.prepare(exampleScene(), {}, kExampleDir, nullptr));
  r.render(stack.slots());
  auto px = readBgra8(gpu, r.compositor().target());
  CHECK(pixel(px, 1920, 600, 980) == std::array<int,4>{0x5B, 0x35, 0x12, 255});      // barra
  CHECK(pixel(px, 1920, 126, 900) == std::array<int,4>{0xF2, 0xC1, 0x3F, 255});      // faixa ciano
  CHECK(pixel(px, 1920, 960, 300)[3] == 0);                                           // resto transparente
  CHECK(matchesGolden(px, 1920, 1080, "oraculo-permanencia.png", 3));
}

TEST_CASE("a meio da entrada está mais abaixo e meio transparente") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080); LayerPreparer prep(gpu);
  LayerStack stack; stack.take(10, exampleScene(), {}, prep.prepare(exampleScene(), {}, kExampleDir, nullptr));
  stack.advance(0.2); r.render(stack.slots());
  auto px = readBgra8(gpu, r.compositor().target());
  int alpha = pixel(px, 1920, 600, 985)[3]; CHECK(alpha > 200); CHECK(alpha < 255);   // easeOut a 50% = 87,5%
  CHECK(pixel(px, 1920, 600, 825)[3] == 0);                                           // o topo ainda não chegou
}

TEST_CASE("uma camada sem recursos, ou com recursos de outra cena, não é desenhada") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080); LayerPreparer prep(gpu);
  LayerStack stack; stack.restore(10, exampleScene(), {});
  r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 600, 980)[3] == 0);     // sem recursos

  auto other = std::make_shared<const Scene>(parseScene(sceneWithNodes(R"({"id":"r","kind":"rect","x":0,"y":0,"width":1920,"height":1080,"fill":"#FFFFFF"})")));
  stack.restore(10, other, {}, prep.prepare(exampleScene(), {}, kExampleDir, nullptr));
  r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 600, 980)[3] == 0);     // recursos de outra cena

  stack.restore(10, exampleScene(), {}, std::make_shared<LayerResources>());
  r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 600, 980)[3] == 0);     // recursos de outro tipo
}

TEST_CASE("composição mais pequena do que a cena: ajusta a cena inteira") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 960, 540); LayerPreparer prep(gpu);
  LayerStack stack; stack.restore(10, exampleScene(), {}, prep.prepare(exampleScene(), {}, kExampleDir, nullptr));
  r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 960, 300, 490) == std::array<int,4>{0x5B, 0x35, 0x12, 255});
}

TEST_CASE("render estável não aloca") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080); LayerPreparer prep(gpu);
  LayerStack stack;
  stack.restore(10, exampleScene(), {}, prep.prepare(exampleScene(), {}, kExampleDir, nullptr));
  stack.restore(12, exampleScene(), {{"f0", "Ana"}}, prep.prepare(exampleScene(), {{"f0", "Ana"}}, kExampleDir, nullptr));
  r.render(stack.slots());
  AllocScope scope; for (int i = 0; i < 50; i++) { stack.advance(0.02); r.render(stack.slots()); }
  CHECK(scope.count() == 0);
}

TEST_CASE("mudar um campo muda o texto desenhado quando chegam os recursos novos") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080); LayerPreparer prep(gpu);
  auto first = prep.prepare(exampleScene(), {{"f0", "I"}}, kExampleDir, nullptr);
  LayerStack stack; stack.restore(10, exampleScene(), {{"f0", "I"}}, first);
  r.render(stack.slots());
  auto narrowName = readBgra8(gpu, r.compositor().target());
  CHECK(pixel(narrowName, 1920, 700, 880) == std::array<int,4>{0x5B, 0x35, 0x12, 255});   // "I" não chega aqui: só barra
  stack.update(10, {{"f0", "WWWWWWWWWWWWWWWWWWWW"}});                                    // sem recursos novos: fica o texto antigo no ar
  r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 700, 880) == std::array<int,4>{0x5B, 0x35, 0x12, 255});
  stack.update(10, {{"f0", "WWWWWWWWWWWWWWWWWWWW"}}, prep.prepare(exampleScene(), {{"f0", "WWWWWWWWWWWWWWWWWWWW"}}, kExampleDir, first.get()));
  r.render(stack.slots());
  auto wideName = readBgra8(gpu, r.compositor().target());
  int changed = 0;
  for (int x = 600; x < 800; x++) changed += pixel(wideName, 1920, x, 880) != pixel(narrowName, 1920, x, 880);
  CHECK(changed > 20);                                                                  // agora há letras brancas nessa linha
}

TEST_CASE("imagens: desenham-se no sítio e saem com a camada") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080); LayerPreparer prep(gpu);
  auto withImage = std::make_shared<const Scene>(parseScene(sceneWithNodes(
      R"({"id":"i","kind":"image","file":"meio-transparente.png","x":100,"y":100,"width":40,"height":40},
         {"id":"natural","kind":"image","file":"meio-transparente.png","x":200,"y":100})")));
  LayerStack stack; stack.restore(3, withImage, {}, prep.prepare(withImage, {}, DATA_DIR, nullptr));
  r.render(stack.slots());
  auto px = readBgra8(gpu, r.compositor().target());
  auto inside = pixel(px, 1920, 120, 120);
  CHECK(inside[3] == 128); CHECK(inside[2] == doctest::Approx(128).epsilon(0.02)); CHECK(inside[0] == 0);
  CHECK(pixel(px, 1920, 141, 120)[3] == 0);
  CHECK(pixel(px, 1920, 202, 102)[3] == 128); CHECK(pixel(px, 1920, 205, 102)[3] == 0);   // sem tamanho: 4×4, o da imagem
  stack.clear(3); r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 120, 120)[3] == 0);
}
