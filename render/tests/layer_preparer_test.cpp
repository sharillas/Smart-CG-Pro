#include <doctest/doctest.h>
#include <smartcg/core/scene_json.h>
#include <smartcg/render/layer_preparer.h>

#include "render_helpers.h"

using namespace smartcg;

namespace {
const std::filesystem::path kExampleDir = std::filesystem::path(EXEMPLOS_DIR) / "cenas" / "oraculo-de-exemplo";
}

TEST_CASE("prepare dá um item por nó e reaproveita o que não muda") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu); auto scene = exampleScene();
  auto a = prep.prepare(scene, {{"f0", "Ana"}}, kExampleDir, nullptr);
  REQUIRE(a->items.size() == scene->nodes.size());  CHECK(a->scene == scene);
  const std::size_t nome = 2, cargo = 3;                                 // ordem dos nós no exemplo: barra, faixa, nome, cargo
  CHECK(a->items[nome].text == "Ana");  CHECK(a->items[nome].texture.srv != nullptr);
  CHECK(a->items[0].texture.srv == nullptr);                             // um retângulo não precisa de textura
  auto b = prep.prepare(scene, {{"f0", "Ana"}, {"f1", "Realizadora"}}, kExampleDir, a.get());
  CHECK(b != a);                                                         // o que já foi entregue ao render nunca muda
  CHECK(b->items[nome].texture.srv == a->items[nome].texture.srv);       // igual: reaproveitada
  CHECK(b->items[cargo].texture.srv != a->items[cargo].texture.srv);     // mudou: nova
  CHECK(b->items[cargo].text == "Realizadora");
}

TEST_CASE("as texturas de outra cena não se reaproveitam") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  auto one = exampleScene();
  auto other = std::make_shared<const Scene>(*one);                      // o mesmo conteúdo, outro objeto
  auto a = prep.prepare(one, {}, kExampleDir, nullptr);
  auto b = prep.prepare(other, {}, kExampleDir, a.get());
  CHECK(b->items[2].texture.srv != a->items[2].texture.srv);
}

TEST_CASE("imagens: uma textura por ficheiro, reaproveitada entre preparações da mesma cena") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  auto scene = std::make_shared<const Scene>(parseScene(sceneWithNodes(
      R"({"id":"a","kind":"image","file":"meio-transparente.png","x":0,"y":0},
         {"id":"b","kind":"image","file":"meio-transparente.png","x":50,"y":0})")));
  auto first = prep.prepare(scene, {}, DATA_DIR, nullptr);
  CHECK(first->items[0].texture.srv == first->items[1].texture.srv);
  CHECK(first->items[0].texture.width == 4);
  auto second = prep.prepare(scene, {}, DATA_DIR, first.get());
  CHECK(second->items[0].texture.srv == first->items[0].texture.srv);
}

TEST_CASE("prepare com uma imagem em falta lança ImageError") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  auto scene = std::make_shared<const Scene>(parseScene(sceneWithNodes(R"({"id":"i","kind":"image","file":"falta.png","width":10,"height":10})")));
  CHECK_THROWS_AS(prep.prepare(scene, {}, DATA_DIR, nullptr), ImageError);
  CHECK_THROWS(prep.prepare(nullptr, {}, DATA_DIR, nullptr));
}

TEST_CASE("uploadBgra cria a textura com os píxeis dados, respeitando o passo de linha") {
  auto gpu = GpuDevice::create(true);
  std::vector<std::uint8_t> padded(2 * 12, 0);                           // 2×2 com passo 12
  padded[0] = 10; padded[1] = 20; padded[2] = 30; padded[3] = 40;        // (0,0)
  padded[12 + 4] = 1; padded[12 + 5] = 2; padded[12 + 6] = 3; padded[12 + 7] = 4;   // (1,1)
  Texture t = uploadBgra(gpu, padded.data(), 2, 2, 12);
  CHECK(t.width == 2); CHECK(t.height == 2);
  auto px = readBgra8(gpu, t.tex.Get());
  CHECK(pixel(px, 2, 0, 0) == std::array<int, 4>{10, 20, 30, 40});
  CHECK(pixel(px, 2, 1, 1) == std::array<int, 4>{1, 2, 3, 4});
  CHECK_THROWS(uploadBgra(gpu, padded.data(), 0, 2, 12));
}
