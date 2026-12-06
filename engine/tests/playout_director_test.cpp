#include <doctest/doctest.h>
#include <smartcg/core/journal.h>
#include <smartcg/outputs/null_output.h>
#include <smartcg/render/readback.h>

#include <chrono>
#include <thread>

#include "engine_helpers.h"
#include "playout_director.h"

using namespace smartcg;
using namespace std::chrono_literals;

namespace {

// Um motor mínimo: biblioteca, ciclo de frames a 50 com relógio simulado, e o diretor.
struct Rig {
  TempWorkspace ws;
  GpuDevice gpu = GpuDevice::create(true);
  std::unique_ptr<SceneLibrary> library;
  std::unique_ptr<FrameLoop> loop;
  std::unique_ptr<PlayoutDirector> director;

  Rig() {
    ws.copyExample();
    ws.write("cenas/sem-imagem/scene.json", sceneWithNodes(R"({"id":"i","kind":"image","file":"falta.png","width":10,"height":10})"));
    library = std::make_unique<SceneLibrary>(ws.path() / "cenas");
    loop = std::make_unique<FrameLoop>(gpu, 1920, 1080);
    std::vector<std::unique_ptr<IOutput>> outputs;
    outputs.push_back(std::make_unique<NullOutput>(kRate50));
    loop->setOutputs(std::move(outputs));
    loop->start();
    director = std::make_unique<PlayoutDirector>(gpu, *library, *loop);
  }
  ~Rig() { loop->stop(); }

  bool waitHold(int layer) {
    return waitUntil([&] {
      for (const LayerInfo& info : loop->status().layers)
        if (info.layer == layer && info.state == "hold") return true;
      return false;
    }, 3.0);
  }
};

}  // namespace

TEST_CASE("play prepara e põe no ar; a camada por omissão é a da cena") {
  Rig rig;
  const PlayoutResult r = rig.director->play("oraculo-de-exemplo", 0, {});
  CHECK(r.status == 200); CHECK(r.layer == 10); CHECK(r.error.empty());
  REQUIRE(rig.waitHold(10));
  const PlayoutResult other = rig.director->play("oraculo-de-exemplo", 4, {{"f0", "Rita"}});
  CHECK(other.layer == 4);
  REQUIRE(rig.waitHold(4));
  CHECK(rig.loop->status().layers.size() == 2);
}

TEST_CASE("o que foi preparado é o que se vê: o programa muda quando a cena entra") {
  Rig rig;
  REQUIRE(waitUntil([&] { return rig.loop->status().fps > 40; }, 2.0));
  const auto empty = rig.loop->programPng(480);
  REQUIRE(rig.director->play("oraculo-de-exemplo", 0, {}).status == 200);
  REQUIRE(rig.waitHold(10));
  CHECK(rig.loop->programPng(480) != empty);
}

TEST_CASE("um pedido que não se consegue preparar é recusado e o que está no ar não muda") {
  Rig rig;
  REQUIRE(rig.director->play("oraculo-de-exemplo", 10, {}).status == 200);
  REQUIRE(rig.waitHold(10));
  const PlayoutResult bad = rig.director->play("sem-imagem", 10, {});
  CHECK(bad.status == 422); CHECK(bad.error.find("falta.png") != std::string::npos);
  std::this_thread::sleep_for(100ms);
  const auto layers = rig.loop->status().layers;
  REQUIRE(layers.size() == 1); CHECK(layers[0].scene == "oraculo-de-exemplo"); CHECK(layers[0].state == "hold");
}

TEST_CASE("cena inexistente: 404; cena com erros: 422") {
  Rig rig;
  CHECK(rig.director->play("nao-ha", 0, {}).status == 404);
  rig.ws.write("cenas/estragada/scene.json", "{ isto não é json");
  const PlayoutResult broken = rig.director->play("estragada", 0, {});
  CHECK(broken.status == 422); CHECK(broken.error.find("estragada") != std::string::npos);
  CHECK(rig.loop->status().layers.empty());
}

TEST_CASE("dois updates seguidos a campos diferentes ficam os dois, no diário e no programa") {
  Rig rig;
  REQUIRE(rig.director->play("oraculo-de-exemplo", 10, {}).status == 200);
  REQUIRE(rig.waitHold(10));
  const auto before = rig.loop->programPng(480);
  CHECK(rig.director->update(10, {{"f0", "Rui"}}).status == 200);
  CHECK(rig.director->update(10, {{"f1", "Som"}}).status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->journal().find("Som") != std::string::npos; }, 2.0));
  const auto entries = parseJournal(rig.loop->journal());
  REQUIRE(entries.size() == 1);
  CHECK(entries[0].fields.at("f0") == "Rui"); CHECK(entries[0].fields.at("f1") == "Som");
  CHECK(rig.loop->programPng(480) != before);                         // os textos novos estão desenhados
  CHECK(rig.loop->status().layers[0].state == "hold");               // sem reanimar

  // O que se vê tem de ser igual a pôr no ar de uma vez com os dois campos: nenhum volta atrás.
  Rig direct;
  REQUIRE(direct.director->play("oraculo-de-exemplo", 10, {{"f0", "Rui"}, {"f1", "Som"}}).status == 200);
  REQUIRE(direct.waitHold(10));
  std::this_thread::sleep_for(100ms);
  CHECK(rig.loop->programPng(480) == direct.loop->programPng(480));
}

TEST_CASE("update numa camada vazia, ou sem campos, não faz nada e não falha") {
  Rig rig;
  CHECK(rig.director->update(7, {{"f0", "x"}}).status == 200);
  REQUIRE(rig.director->play("oraculo-de-exemplo", 10, {}).status == 200);
  CHECK(rig.director->update(10, {}).status == 200);
  std::this_thread::sleep_for(100ms);
  CHECK(rig.loop->status().layers.size() == 1);
}

TEST_CASE("stop tira do ar; clearAll limpa tudo e um update a seguir já não ressuscita nada") {
  Rig rig;
  REQUIRE(rig.director->play("oraculo-de-exemplo", 10, {}).status == 200);
  REQUIRE(rig.waitHold(10));
  CHECK(rig.director->stop(10).status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->status().layers.empty(); }, 3.0));
  REQUIRE(rig.director->play("oraculo-de-exemplo", 3, {}).status == 200);
  REQUIRE(rig.waitHold(3));
  CHECK(rig.director->clearAll().status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->status().layers.empty(); }, 2.0));
  CHECK(rig.director->update(3, {{"f0", "x"}}).status == 200);
  std::this_thread::sleep_for(100ms);
  CHECK(rig.loop->status().layers.empty());
}

TEST_CASE("restore põe direto em permanência") {
  Rig rig;
  const PlayoutResult r = rig.director->restore(6, "oraculo-de-exemplo", {{"f0", "Ana"}});
  CHECK(r.status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->status().layers.size() == 1; }, 2.0));
  CHECK(rig.loop->status().layers[0].state == "hold");
  CHECK(rig.director->restore(6, "nao-ha", {}).status == 404);
}

TEST_CASE("a entrada de uma cena com uma imagem enorme não faz o ritmo perder frames") {
  Rig rig;
  {
    const int side = 3000;                                            // 36 MB de píxeis: abrir isto demora vários frames
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(side) * side * 4);
    for (std::size_t i = 0; i < pixels.size(); i += 4) { pixels[i] = static_cast<std::uint8_t>(i * 7); pixels[i + 1] = static_cast<std::uint8_t>(i >> 9); pixels[i + 2] = 90; pixels[i + 3] = 255; }
    std::filesystem::create_directories(rig.ws.path() / "cenas" / "pesada");
    REQUIRE(savePng(rig.ws.path() / "cenas" / "pesada" / "fundo.png", pixels, side, side));
    rig.ws.write("cenas/pesada/scene.json", sceneWithNodes(R"({"id":"fundo","kind":"image","file":"fundo.png","x":0,"y":0,"width":1920,"height":1080})"));
  }
  REQUIRE(waitUntil([&] { return rig.loop->status().fps > 40; }, 2.0));
  std::this_thread::sleep_for(300ms);                                 // deixa o ritmo assentar
  const auto before = rig.loop->status().framesDropped;
  const auto started = std::chrono::steady_clock::now();
  REQUIRE(rig.director->play("pesada", 0, {}).status == 200);
  const double prepareMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
  REQUIRE(waitUntil([&] { return rig.loop->status().layers.size() == 1; }, 5.0));
  std::this_thread::sleep_for(200ms);
  MESSAGE("preparar a cena pesada demorou " << prepareMs << " ms");
  CHECK(prepareMs > 40.0);                                            // senão o teste não prova nada: tem de custar mais de dois frames
  CHECK(rig.loop->status().framesDropped - before <= 1);              // com a preparação no fio de render seriam vários
}

TEST_CASE("a antevisão prepara-se como um grafismo, sem tocar no programa") {
  Rig rig;
  const auto emptyPreview = rig.loop->previewPng(480), emptyProgram = rig.loop->programPng(480);
  CHECK(rig.director->preview("oraculo-de-exemplo", {{"f0", "Ana"}}).status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->previewPng(480) != emptyPreview; }, 3.0));
  const auto ana = rig.loop->previewPng(480);
  CHECK(rig.loop->status().layers.empty()); CHECK(rig.loop->programPng(480) == emptyProgram);
  // Escrever noutro campo muda a antevisão; pedir a mesma coisa outra vez não a estraga.
  CHECK(rig.director->preview("oraculo-de-exemplo", {{"f0", "Ana"}, {"f1", "Realizadora"}}).status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->previewPng(480) != ana; }, 3.0));
  const auto both = rig.loop->previewPng(480);
  CHECK(rig.director->preview("oraculo-de-exemplo", {{"f0", "Ana"}, {"f1", "Realizadora"}}).status == 200);
  std::this_thread::sleep_for(150ms);
  CHECK(rig.loop->previewPng(480) == both);
  // O que não se consegue mostrar é recusado e a antevisão fica como estava.
  CHECK(rig.director->preview("não-existe", {}).status == 404);
  CHECK(rig.director->preview("sem-imagem", {}).status == 422);
  std::this_thread::sleep_for(150ms);
  CHECK(rig.loop->previewPng(480) == both);
  CHECK(rig.director->preview("", {}).status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->previewPng(480) == emptyPreview; }, 3.0));
}

TEST_CASE("pôr no ar o que está na antevisão não deixa a antevisão sem imagem") {
  Rig rig;
  const auto emptyPreview = rig.loop->previewPng(480);
  CHECK(rig.director->preview("oraculo-de-exemplo", {{"f0", "Ana"}}).status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->previewPng(480) != emptyPreview; }, 3.0));
  const auto ana = rig.loop->previewPng(480);
  CHECK(rig.director->play("oraculo-de-exemplo", 10, {{"f0", "Ana"}}).status == 200);
  REQUIRE(rig.waitHold(10));
  CHECK(rig.director->stop(10).status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->status().layers.empty(); }, 3.0));
  CHECK(rig.loop->previewPng(480) == ana);
}

namespace {
// O oráculo de exemplo, como o editor o mandaria, com o nome noutra posição.
std::string draft(int x, const std::string& extra = "") {
  return R"j({"format":"smartcg.scene","version":1,"id":"oraculo-de-exemplo","name":"Rascunho","width":1920,"height":1080,
    "fields":[{"id":"f0","title":"Nome","default":"Maria"}],
    "nodes":[{"id":"barra","kind":"rect","x":120,"y":820,"width":1100,"height":170,"fill":"#12355B"},
             {"id":"nome","kind":"text","x":)j" + std::to_string(x) + R"j(,"y":845,"field":"f0","text":"Maria","fontSize":64})j" + extra + "]}";
}
}  // namespace

TEST_CASE("o editor mostra um rascunho no palco e devolve a caixa de cada nó") {
  Rig rig;
  const auto emptyStage = rig.loop->editorPng(480), emptyProgram = rig.loop->programPng(480), emptyPreview = rig.loop->previewPng(480);
  const EditorResult r = rig.director->editor("oraculo-de-exemplo", draft(170), {}, 1, 0);
  REQUIRE(r.status == 200);
  CHECK(r.width == 1920); CHECK(r.height == 1080);
  REQUIRE(r.boxes.size() == 2);
  CHECK(r.boxes[0].id == "barra"); CHECK(r.boxes[0].x == 120); CHECK(r.boxes[0].width == 1100);
  CHECK(r.boxes[1].id == "nome"); CHECK(r.boxes[1].width > 100); CHECK(r.boxes[1].height > 40); CHECK(r.boxes[1].x <= 170);
  REQUIRE(waitUntil([&] { return rig.loop->editorPng(480) != emptyStage; }, 3.0));
  CHECK(rig.loop->programPng(480) == emptyProgram); CHECK(rig.loop->previewPng(480) == emptyPreview);
  CHECK(rig.loop->status().layers.empty());

  // Mover o nó muda a caixa e a imagem; os campos também contam.
  const auto first = rig.loop->editorPng(480);
  const EditorResult moved = rig.director->editor("oraculo-de-exemplo", draft(600), {}, 1, 0);
  CHECK(moved.boxes[1].x > r.boxes[1].x + 400);
  REQUIRE(waitUntil([&] { return rig.loop->editorPng(480) != first; }, 3.0));
  const EditorResult named = rig.director->editor("oraculo-de-exemplo", draft(600), {{"f0", "Um nome bastante mais comprido"}}, 1, 0);
  CHECK(named.boxes[1].width > moved.boxes[1].width);
}

TEST_CASE("um rascunho com erros é recusado com o motivo e o palco fica como estava") {
  Rig rig;
  REQUIRE(rig.director->editor("oraculo-de-exemplo", draft(170), {}, 1, 0).status == 200);
  std::this_thread::sleep_for(150ms);
  const auto good = rig.loop->editorPng(480);
  const EditorResult broken = rig.director->editor("oraculo-de-exemplo", "{ isto não é json", {}, 1, 0);
  CHECK(broken.status == 422); CHECK_FALSE(broken.error.empty());
  const EditorResult badKind = rig.director->editor("oraculo-de-exemplo", draft(170, R"(,{"id":"x","kind":"triângulo"})"), {}, 1, 0);
  CHECK(badKind.status == 422); CHECK(badKind.error.find("kind") != std::string::npos);
  const EditorResult noImage = rig.director->editor("oraculo-de-exemplo", draft(170, R"(,{"id":"x","kind":"image","file":"assets/falta.png"})"), {}, 1, 0);
  CHECK(noImage.status == 422);
  CHECK(rig.director->editor("../fora", draft(170), {}, 1, 0).status == 400);
  CHECK(rig.director->editor("a/b", draft(170), {}, 1, 0).status == 400);
  std::this_thread::sleep_for(150ms);
  CHECK(rig.loop->editorPng(480) == good);
  // Depois de um erro continua a aceitar rascunhos bons, e um pedido vazio esvazia o palco.
  CHECK(rig.director->editor("oraculo-de-exemplo", draft(300), {}, 1, 0).status == 200);
  REQUIRE(waitUntil([&] { return rig.loop->editorPng(480) != good; }, 3.0));
  CHECK(rig.director->editor({}, {}, {}, 1, 0).status == 200);
}

TEST_CASE("o mesmo rascunho noutro instante não volta a ser preparado") {
  Rig rig;
  const std::string scene = draft(170);
  REQUIRE(rig.director->editor("oraculo-de-exemplo", scene, {}, 1, 0).status == 200);
  QElapsedTimer timer; timer.start();
  for (int i = 0; i < 50; i++) REQUIRE(rig.director->editor("oraculo-de-exemplo", scene, {}, 0, i * 0.01).status == 200);
  CHECK(timer.elapsed() < 500);   // 50 instantes de uma animação: nada de desenhar texto 50 vezes
}
