#include <doctest/doctest.h>
#include <smartcg/core/scene_json.h>
#include <smartcg/render/layer_preparer.h>

#include <chrono>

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

TEST_CASE("as texturas de uma cena de outra pasta não se reaproveitam") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  auto one = exampleScene();
  auto other = std::make_shared<const Scene>(*one);                      // o mesmo conteúdo, outro objeto
  auto a = prep.prepare(one, {}, kExampleDir, nullptr);
  auto b = prep.prepare(other, {}, kExampleDir.parent_path(), a.get());
  CHECK(b->items[2].texture.srv != a->items[2].texture.srv);
}

TEST_CASE("outra versão da mesma cena reaproveita os textos que se desenham iguais e só esses") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  const std::string base = R"({"id":"barra","kind":"rect","x":0,"y":0,"width":100,"height":10},
    {"id":"nome","kind":"text","x":%X%,"y":100,"text":"Ana","fontSize":%S%,"color":"%C%"},
    {"id":"cargo","kind":"text","x":10,"y":200,"text":"Realizadora","fontSize":30})";
  const auto version = [&](const std::string& x, const std::string& size, const std::string& color) {
    std::string text = base;
    text.replace(text.find("%X%"), 3, x); text.replace(text.find("%S%"), 3, size); text.replace(text.find("%C%"), 3, color);
    return std::make_shared<const Scene>(parseScene(sceneWithNodes(text)));
  };
  auto a = prep.prepare(version("10", "64", "#FFFFFF"), {}, kExampleDir, nullptr);
  auto moved = prep.prepare(version("500", "64", "#FFFFFF"), {}, kExampleDir, a.get());      // só mudou de sítio
  CHECK(moved->items[1].texture.srv == a->items[1].texture.srv); CHECK(moved->items[2].texture.srv == a->items[2].texture.srv);
  auto bigger = prep.prepare(version("500", "80", "#FFFFFF"), {}, kExampleDir, moved.get()); // outra letra: desenha-se de novo
  CHECK(bigger->items[1].texture.srv != moved->items[1].texture.srv); CHECK(bigger->items[2].texture.srv == moved->items[2].texture.srv);
  auto red = prep.prepare(version("500", "80", "#FF0000"), {}, kExampleDir, bigger.get());
  CHECK(red->items[1].texture.srv != bigger->items[1].texture.srv);
  CHECK(red->items[1].texture.width == bigger->items[1].texture.width);
}

TEST_CASE("outra versão da mesma cena reaproveita uma imagem enquanto o ficheiro não mudar") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("smartcg-prep-" + std::to_string(GetCurrentProcessId()));
  std::filesystem::create_directories(dir);
  std::filesystem::copy_file(std::filesystem::path(DATA_DIR) / "meio-transparente.png", dir / "logo.png", std::filesystem::copy_options::overwrite_existing);
  const auto version = [&](int x) {
    return std::make_shared<const Scene>(parseScene(sceneWithNodes(R"({"id":"a","kind":"image","file":"logo.png","x":)" + std::to_string(x) + "}")));
  };
  auto a = prep.prepare(version(0), {}, dir, nullptr);
  auto b = prep.prepare(version(50), {}, dir, a.get());
  CHECK(b->items[0].texture.srv == a->items[0].texture.srv);
  // O ficheiro foi gravado outra vez (outra data): lê-se de novo.
  std::filesystem::last_write_time(dir / "logo.png", std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5));
  auto c = prep.prepare(version(50), {}, dir, b.get());
  CHECK(c->items[0].texture.srv != b->items[0].texture.srv);
  std::filesystem::remove_all(dir);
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

namespace {

// Um leitor de SVG a fingir: anota o que lhe pediram e devolve uma imagem branca do tamanho pedido
// (30 × 20 quando não lhe dizem o tamanho, como se fosse o que o ficheiro diz).
struct FakeVector {
  struct Call {
    std::filesystem::path file;
    int width, height;
  };
  std::vector<Call> calls;
  LayerPreparer::VectorDecoder decoder() {
    return [this](const std::filesystem::path& file, int width, int height) {
      calls.push_back({file, width, height});
      ImagePixels pixels;
      pixels.width = width > 0 ? width : 30;
      pixels.height = height > 0 ? height : 20;
      pixels.bgra.assign(static_cast<std::size_t>(pixels.width) * pixels.height * 4, 255);
      return pixels;
    };
  }
};

std::shared_ptr<const Scene> vectorScene(int x, int width, int height) {
  const std::string size = width > 0 ? R"(,"width":)" + std::to_string(width) + R"(,"height":)" + std::to_string(height) : std::string();
  return std::make_shared<const Scene>(parseScene(sceneWithNodes(
      R"({"id":"a","kind":"image","file":"logo.svg","x":)" + std::to_string(x) + ",\"y\":0" + size + R"(},
         {"id":"b","kind":"image","file":"logo.svg","x":900,"y":0)" + size + R"(},
         {"id":"c","kind":"image","file":"logo.svg","x":0,"y":500})")));
}

}  // namespace

TEST_CASE("um SVG é desenhado pelo leitor dado, no tamanho a que vai aparecer na saída") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  FakeVector fake; prep.setVectorDecoder(fake.decoder());
  auto scene = vectorScene(0, 400, 100);                                 // a cena dos testes tem 1920 × 1080
  auto first = prep.prepare(scene, {}, DATA_DIR, nullptr);
  REQUIRE(fake.calls.size() == 2);                                       // o mesmo ficheiro no mesmo tamanho desenha-se uma vez
  CHECK(fake.calls[0].file == std::filesystem::path(DATA_DIR) / "logo.svg");
  CHECK(fake.calls[0].width == 400); CHECK(fake.calls[0].height == 100);
  CHECK(fake.calls[1].width == 0);  CHECK(fake.calls[1].height == 0);    // sem tamanho na cena: o que o ficheiro disser
  CHECK(first->items[0].texture.width == 400);
  CHECK(first->items[0].texture.srv == first->items[1].texture.srv);
  CHECK(first->items[2].texture.width == 30);
  CHECK(first->items[2].texture.srv != first->items[0].texture.srv);

  // Numa saída com o dobro do tamanho, o SVG com tamanho na cena desenha-se com o dobro dos píxeis.
  prep.setOutputSize(3840, 2160);
  auto uhd = prep.prepare(scene, {}, DATA_DIR, first.get());
  REQUIRE(fake.calls.size() == 3);
  CHECK(fake.calls[2].width == 800); CHECK(fake.calls[2].height == 200);
  CHECK(uhd->items[0].texture.width == 800);
  CHECK(uhd->items[2].texture.srv == first->items[2].texture.srv);       // o que não tem tamanho na cena não muda
}

TEST_CASE("outra versão da cena reaproveita um SVG enquanto o tamanho e o ficheiro não mudarem") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  FakeVector fake; prep.setVectorDecoder(fake.decoder());
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("smartcg-svg-" + std::to_string(GetCurrentProcessId()));
  std::filesystem::create_directories(dir);
  std::filesystem::copy_file(std::filesystem::path(DATA_DIR) / "meio-transparente.png", dir / "logo.svg", std::filesystem::copy_options::overwrite_existing);
  auto a = prep.prepare(vectorScene(0, 400, 100), {}, dir, nullptr);
  const std::size_t drawn = fake.calls.size();
  auto moved = prep.prepare(vectorScene(50, 400, 100), {}, dir, a.get());        // arrastado: nada se desenha de novo
  CHECK(fake.calls.size() == drawn);
  CHECK(moved->items[0].texture.srv == a->items[0].texture.srv);
  auto resized = prep.prepare(vectorScene(50, 500, 100), {}, dir, moved.get());  // outro tamanho: desenha-se esse
  CHECK(fake.calls.size() == drawn + 1);
  CHECK(resized->items[0].texture.width == 500);
  CHECK(resized->items[2].texture.srv == a->items[2].texture.srv);
  std::filesystem::last_write_time(dir / "logo.svg", std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5));
  auto saved = prep.prepare(vectorScene(60, 500, 100), {}, dir, resized.get());  // o ficheiro foi gravado outra vez
  CHECK(fake.calls.size() == drawn + 3);
  CHECK(saved->items[0].texture.srv != resized->items[0].texture.srv);
  std::filesystem::remove_all(dir);
}

TEST_CASE("um SVG sem leitor, com um leitor que falha ou que não desenha nada é recusado com ImageError") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  auto scene = vectorScene(0, 400, 100);
  CHECK_THROWS_AS(prep.prepare(scene, {}, DATA_DIR, nullptr), ImageError);
  prep.setVectorDecoder([](const std::filesystem::path&, int, int) -> ImagePixels { throw ImageError("o SVG tem texto"); });
  CHECK_THROWS_WITH_AS(prep.prepare(scene, {}, DATA_DIR, nullptr), "o SVG tem texto", ImageError);
  prep.setVectorDecoder([](const std::filesystem::path&, int, int) { return ImagePixels{}; });
  CHECK_THROWS_AS(prep.prepare(scene, {}, DATA_DIR, nullptr), ImageError);
}

TEST_CASE("isVectorImage reconhece .svg sem distinguir maiúsculas") {
  CHECK(isVectorImage("assets/logo.svg")); CHECK(isVectorImage("LOGO.SVG")); CHECK(isVectorImage("a.Svg"));
  CHECK_FALSE(isVectorImage("logo.png")); CHECK_FALSE(isVectorImage("svg")); CHECK_FALSE(isVectorImage("")); CHECK_FALSE(isVectorImage("logo.svgz"));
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
