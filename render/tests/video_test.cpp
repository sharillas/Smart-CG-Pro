#include <doctest/doctest.h>
#include <smartcg/core/layers.h>
#include <smartcg/core/scene_json.h>
#include <smartcg/render/layer_preparer.h>
#include <smartcg/render/scene_renderer.h>

#include "render_helpers.h"

using namespace smartcg;

namespace {

const std::filesystem::path kVideos = VIDEO_DATA_DIR;  // os .mov pequenos do núcleo: frames de 0,04 s, vermelho no início e verde no fim
const std::filesystem::path kSeqDir = std::filesystem::path(DATA_DIR);

std::shared_ptr<const Scene> videoScene(const std::string& extra) {
  return std::make_shared<const Scene>(parseScene(sceneWithNodes(R"({"id":"v","kind":"video","x":100,"y":100,"width":320,"height":320)" + extra + "}")));
}

// Desenha uma camada com o vídeo, `frames` frames de 0,04 s depois de entrar, e devolve o píxel do meio do vídeo.
std::array<int, 4> centerAfter(const std::filesystem::path& dir, const std::string& extra, int frames) {
  auto gpu = GpuDevice::create(true);
  SceneRenderer r(gpu, 1920, 1080);
  LayerPreparer prep(gpu);
  auto scene = videoScene(extra);
  LayerStack stack;
  stack.take(1, scene, {}, prep.prepare(scene, {}, dir, nullptr));
  for (int i = 0; i < frames; i++) stack.advance(0.04);
  r.render(stack.slots());
  return pixel(readBgra8(gpu, r.compositor().target()), 1920, 260, 260);
}

bool closeTo(const std::array<int, 4>& got, const std::array<int, 4>& want, int tolerance) {
  for (int i = 0; i < 4; i++)
    if (std::abs(got[static_cast<std::size_t>(i)] - want[static_cast<std::size_t>(i)]) > tolerance) return false;
  return true;
}

constexpr std::array<int, 4> kRed{0, 0, 255, 255}, kGreen{0, 255, 0, 255}, kNothing{0, 0, 0, 0};  // B, G, R, A

}  // namespace

TEST_CASE("um vídeo HAP desenha o frame do tempo da camada") {
  CHECK(closeTo(centerAfter(kVideos, R"(,"file":"hap_dxt1.mov")", 0), kRed, 4));       // frame 0
  CHECK(closeTo(centerAfter(kVideos, R"(,"file":"hap_dxt1.mov")", 3), kGreen, 4));     // frame 3, 0,12 s depois
}

TEST_CASE("HAP Q converte de YCoCg e HAP Alpha multiplica o alfa") {
  CHECK(closeTo(centerAfter(kVideos, R"(,"file":"hap_q_single.mov")", 0), {0, 1, 254, 255}, 6));
  CHECK(closeTo(centerAfter(kVideos, R"(,"file":"hap_q_single.mov")", 3), {1, 255, 1, 255}, 6));
  CHECK(closeTo(centerAfter(kVideos, R"(,"file":"hap_alpha_snappy.mov")", 0), kRed, 4));
  CHECK(closeTo(centerAfter(kVideos, R"(,"file":"hap_alpha_snappy.mov")", 3), kNothing, 2));  // verde com alfa 0: nada se vê
}

TEST_CASE("sem loop o vídeo fica no último frame ou desaparece; com loop recomeça") {
  const std::string file = R"(,"file":"hap_dxt1.mov")";
  CHECK(closeTo(centerAfter(kVideos, file, 50), kGreen, 4));                                 // fim parado (o padrão)
  CHECK(closeTo(centerAfter(kVideos, file + R"(,"end":"hide")", 50), kNothing, 2));          // fim escondido
  CHECK(closeTo(centerAfter(kVideos, file + R"(,"loop":true)", 4), kRed, 4));                // 4 frames: dá a volta
  CHECK(closeTo(centerAfter(kVideos, file + R"(,"loop":true)", 7), kGreen, 4));
}

TEST_CASE("uma sequência de PNG desenha-se com o alfa multiplicado") {
  const std::string file = R"(,"file":"seq","fps":25)";
  CHECK(closeTo(centerAfter(kSeqDir, file, 0), {255, 0, 0, 255}, 2));                        // azul opaco
  CHECK(closeTo(centerAfter(kSeqDir, file, 1), {128, 128, 128, 128}, 3));                    // branco a meio alfa
}

TEST_CASE("o vídeo tem a caixa do ficheiro quando a cena não dá medidas, e reaproveita-se numa versão nova") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  auto bare = std::make_shared<const Scene>(parseScene(sceneWithNodes(R"({"id":"v","kind":"video","file":"hap_q_single.mov","x":10,"y":20})")));
  auto a = prep.prepare(bare, {}, kVideos, nullptr);
  const auto boxes = nodeBoxes(*bare, *a);
  REQUIRE(boxes.size() == 1);
  CHECK(boxes[0].width == 32); CHECK(boxes[0].height == 32);

  auto again = std::make_shared<const Scene>(*bare);
  auto b = prep.prepare(again, {}, kVideos, a.get());
  CHECK(b->items[0].video == a->items[0].video);                                           // o mesmo vídeo continua a tocar
}

TEST_CASE("um vídeo que o motor não toca diz porquê") {
  auto gpu = GpuDevice::create(true); LayerPreparer prep(gpu);
  auto scene = std::make_shared<const Scene>(parseScene(sceneWithNodes(R"({"id":"v","kind":"video","file":"prores.mov","x":0,"y":0})")));
  CHECK_THROWS_AS(prep.prepare(scene, {}, kVideos, nullptr), MediaError);
  auto missing = std::make_shared<const Scene>(parseScene(sceneWithNodes(R"({"id":"v","kind":"video","file":"nao-existe.mov","x":0,"y":0})")));
  CHECK_THROWS_AS(prep.prepare(missing, {}, kVideos, nullptr), MediaError);
}
