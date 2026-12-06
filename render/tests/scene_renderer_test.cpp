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

namespace {

// Desenha uma cena feita à mão a 1920 × 1080, em permanência ou num instante da entrada (tIn ≥ 0).
std::vector<std::uint8_t> renderScene(const std::string& sceneJson, double tIn = -1) {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080); LayerPreparer prep(gpu);
  auto scene = std::make_shared<const Scene>(parseScene(sceneJson));
  auto prepared = prep.prepare(scene, {}, kExampleDir, nullptr);
  LayerStack stack;
  if (tIn < 0) stack.restore(10, scene, {}, prepared);
  else { stack.take(10, scene, {}, prepared); stack.advance(tIn); }
  r.render(stack.slots());
  return readBgra8(gpu, r.compositor().target());
}

int alphaAt(const std::vector<std::uint8_t>& px, int x, int y) { return pixel(px, 1920, x, y)[3]; }

// A coluna mais à direita com alguma coisa desenhada entre as linhas y0 e y1; -1 se não houver nada.
int rightmostPainted(const std::vector<std::uint8_t>& px, int y0, int y1) {
  for (int x = 1919; x >= 0; x--)
    for (int y = y0; y < y1; y++)
      if (alphaAt(px, x, y) > 0) return x;
  return -1;
}

}  // namespace

TEST_CASE("uma elipse enche o meio da sua caixa e deixa os cantos vazios") {
  const auto px = renderScene(sceneWithNodes(R"({"id":"e","kind":"ellipse","x":100,"y":100,"width":400,"height":200,"fill":"#FFFFFF"})"));
  CHECK(pixel(px, 1920, 300, 200) == std::array<int,4>{255, 255, 255, 255});   // o centro
  CHECK(alphaAt(px, 300, 103) == 255); CHECK(alphaAt(px, 497, 200) == 255);     // junto às arestas de cima e da direita
  CHECK(alphaAt(px, 105, 105) == 0); CHECK(alphaAt(px, 495, 295) == 0);         // os cantos da caixa
  CHECK(alphaAt(px, 130, 130) == 0);                                            // dentro da caixa, fora da elipse
  CHECK(alphaAt(px, 505, 200) == 0); CHECK(alphaAt(px, 300, 305) == 0);         // fora da caixa
  int soft = 0;                                                                 // a aresta é suavizada: há píxeis a meio caminho
  for (int x = 100; x < 500; x++) soft += alphaAt(px, x, 130) > 0 && alphaAt(px, x, 130) < 255;
  CHECK(soft >= 2);
}

TEST_CASE("um nó invisível fica na cena mas não é desenhado") {
  const auto px = renderScene(sceneWithNodes(R"({"id":"a","kind":"rect","x":100,"y":100,"width":200,"height":200,"fill":"#FFFFFF","visible":false},
    {"id":"b","kind":"rect","x":400,"y":100,"width":200,"height":200,"fill":"#FFFFFF"})"));
  CHECK(alphaAt(px, 200, 200) == 0); CHECK(alphaAt(px, 500, 200) == 255);
}

TEST_CASE("os recortes escondem a fração pedida de cada lado, e só enquanto a animação os pede") {
  const std::string scene = sceneWith(R"("nodes":[{"id":"a","kind":"rect","x":100,"y":100,"width":400,"height":200,"fill":"#FFFFFF"}],
    "segments":{"in":{"duration":1,"tracks":[{"node":"a","property":"clipRight","keys":[{"t":0,"v":0.5},{"t":1,"v":0}]},
                                              {"node":"a","property":"clipLeft","keys":[{"t":0,"v":0.25},{"t":1,"v":0}]},
                                              {"node":"a","property":"clipTop","keys":[{"t":0,"v":0.5},{"t":1,"v":0}]}]}})");
  const auto start = renderScene(scene, 0.0);       // fica à vista de x = 200 a 300 e de y = 200 a 300
  CHECK(alphaAt(start, 250, 250) == 255);
  CHECK(alphaAt(start, 150, 250) == 0); CHECK(alphaAt(start, 350, 250) == 0); CHECK(alphaAt(start, 250, 150) == 0);
  CHECK(alphaAt(start, 205, 205) == 255); CHECK(alphaAt(start, 295, 295) == 255);
  const auto hold = renderScene(scene);              // em permanência não há recorte
  CHECK(alphaAt(hold, 150, 150) == 255); CHECK(alphaAt(hold, 450, 250) == 255);
  // Escondido por inteiro não se desenha.
  const auto gone = renderScene(sceneWith(R"("nodes":[{"id":"a","kind":"rect","x":100,"y":100,"width":400,"height":200,"fill":"#FFFFFF"}],
    "segments":{"in":{"duration":1,"tracks":[{"node":"*","property":"clipBottom","keys":[{"t":0,"v":1}]}]}})"), 0.0);
  CHECK(rightmostPainted(gone, 0, 1080) == -1);
}

TEST_CASE("o recorte de um nó não fica para os nós seguintes nem para o frame seguinte") {
  auto gpu = GpuDevice::create(true); SceneRenderer r(gpu, 1920, 1080); LayerPreparer prep(gpu);
  auto scene = std::make_shared<const Scene>(parseScene(sceneWith(R"("nodes":[
    {"id":"a","kind":"rect","x":100,"y":100,"width":400,"height":200,"fill":"#FFFFFF"},
    {"id":"b","kind":"rect","x":100,"y":500,"width":400,"height":200,"fill":"#FFFFFF"}],
    "segments":{"in":{"duration":1,"tracks":[{"node":"a","property":"clipRight","keys":[{"t":0,"v":0.5},{"t":1,"v":0.5}]}]}})")));
  LayerStack stack; stack.take(10, scene, {}, prep.prepare(scene, {}, kExampleDir, nullptr));
  r.render(stack.slots());
  auto px = readBgra8(gpu, r.compositor().target());
  CHECK(alphaAt(px, 450, 200) == 0); CHECK(alphaAt(px, 450, 600) == 255);    // o segundo nó vê-se inteiro
  AllocScope scope; for (int i = 0; i < 20; i++) { stack.advance(0.02); r.render(stack.slots()); }
  CHECK(scope.count() == 0);                                                    // recortar não aloca
  stack.clearAll(); stack.restore(10, exampleScene(), {}, prep.prepare(exampleScene(), {}, kExampleDir, nullptr));
  r.render(stack.slots());
  CHECK(pixel(readBgra8(gpu, r.compositor().target()), 1920, 1000, 980)[3] == 255);   // a barra do oráculo, à direita, vê-se
}

TEST_CASE("um texto mais largo do que a largura máxima aperta-se até caber, e um que cabe fica como está") {
  const std::string wide = R"({"id":"t","kind":"text","x":100,"y":100,"text":"WWWWWWWWWWWW","fontSize":64)";
  const auto free = renderScene(sceneWithNodes(wide + "}"));
  const auto squeezed = renderScene(sceneWithNodes(wide + R"(,"maxWidth":200})"));
  const int freeRight = rightmostPainted(free, 60, 240), squeezedRight = rightmostPainted(squeezed, 60, 240);
  CHECK(freeRight > 500);
  CHECK(squeezedRight <= 302); CHECK(squeezedRight >= 280);        // ocupa a largura máxima, sem a passar
  const std::string narrow = R"({"id":"t","kind":"text","x":100,"y":100,"text":"Ana","fontSize":64)";
  CHECK(rightmostPainted(renderScene(sceneWithNodes(narrow + R"(,"maxWidth":800})")), 60, 240) == rightmostPainted(renderScene(sceneWithNodes(narrow + "}")), 60, 240));
  // Alinhado à direita, o texto apertado acaba no mesmo sítio: no x do nó.
  const auto right = renderScene(sceneWithNodes(R"({"id":"t","kind":"text","x":900,"y":100,"text":"WWWWWWWWWWWW","fontSize":64,"align":"right","maxWidth":200})"));
  const int rightEdge = rightmostPainted(right, 60, 240);
  CHECK(rightEdge <= 902); CHECK(rightEdge >= 880);
}

TEST_CASE("as caixas dos nós são as do que se desenha") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  auto scene = std::make_shared<const Scene>(parseScene(sceneWithNodes(R"(
    {"id":"barra","kind":"rect","x":10,"y":20,"width":300,"height":40},
    {"id":"bola","kind":"ellipse","x":50,"y":60,"width":70,"height":80,"visible":false},
    {"id":"livre","kind":"text","x":100,"y":200,"text":"WWWWWWWWWWWW","fontSize":64},
    {"id":"apertado","kind":"text","x":100,"y":400,"text":"WWWWWWWWWWWW","fontSize":64,"maxWidth":200})")));
  const auto prepared = prep.prepare(scene, {}, kExampleDir, nullptr);
  const std::vector<NodeBox> boxes = nodeBoxes(*scene, *prepared);
  REQUIRE(boxes.size() == 4);
  CHECK(boxes[0].id == "barra"); CHECK(boxes[0].x == 10); CHECK(boxes[0].y == 20); CHECK(boxes[0].width == 300); CHECK(boxes[0].height == 40);
  CHECK(boxes[1].id == "bola"); CHECK(boxes[1].width == 70);                                  // os invisíveis também têm caixa
  CHECK(boxes[2].width > 400); CHECK(boxes[2].height > 40); CHECK(boxes[2].x <= 100); CHECK(boxes[2].x > 80);
  CHECK(boxes[3].width == doctest::Approx(200)); CHECK(boxes[3].height == doctest::Approx(boxes[2].height));
  // Recursos de outra cena não servem.
  CHECK(nodeBoxes(*exampleScene(), *prepared).empty());
}
