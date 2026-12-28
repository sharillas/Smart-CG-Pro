#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <smartcg/core/pose.h>
#include <smartcg/core/preset_library.h>
#include <smartcg/core/scene_json.h>
#include <smartcg/core/scene_store.h>

#include <fstream>
#include <functional>

#include "helpers.h"
#include "temp_dir.h"

using namespace smartcg;
namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

int status(const std::function<void()>& f) {
  try { f(); } catch (const RundownError& e) { return e.status(); }
  return 200;
}

void write(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary) << text;
}

// Um preset em disco: uma pasta com scene.json e, se se quiser, preset.json.
void makePreset(const fs::path& root, const std::string& folder, const std::string& name, const std::string& meta = "") {
  const std::string scene = R"({"format":"smartcg.scene","version":1,"id":")" + folder + R"(","name":")" + name +
                            R"(","width":1920,"height":1080,"fields":[{"id":"f0","title":"Nome","type":"text","default":"Ana"}],)"
                            R"("nodes":[{"id":"b","kind":"rect","x":10,"y":20,"width":300,"height":80,"fill":"#112233"},)"
                            R"({"id":"t","kind":"text","x":20,"y":30,"field":"f0","text":"Ana","fontFamily":"Arial","fontSize":40,"color":"#FFFFFF"}],)"
                            R"("segments":{"in":{"duration":0.4,"tracks":[]},"out":{"duration":0.4,"tracks":[]}}})";
  write(root / folder / "scene.json", scene);
  if (!meta.empty()) write(root / folder / "preset.json", meta);
}

}  // namespace

TEST_CASE("o catálogo junta a biblioteca instalada e os presets do utilizador, por categoria e nome") {
  TempDir w;
  const fs::path lib = w.dir / "biblioteca", mine = w.dir / "presets";
  makePreset(lib, "faixa", "Faixa", R"({"category":"Oráculos","description":"Uma faixa."})");
  makePreset(lib, "barra", "Barra", R"({"category":"Oráculos"})");
  makePreset(lib, "marcador", "Marcador", R"({"category":"Marcadores"})");
  makePreset(mine, "meu", "O meu");
  PresetLibrary library(lib, mine);
  const auto list = library.list();
  REQUIRE(list.size() == 4);
  CHECK(list[0].id == "biblioteca/marcador");  // Marcadores antes de Oráculos
  CHECK(list[1].id == "biblioteca/barra");     // dentro da categoria, por nome
  CHECK(list[2].id == "biblioteca/faixa");
  CHECK(list[2].description == "Uma faixa.");
  CHECK(list[2].name == "Faixa");
  CHECK(list[2].width == 1920);
  CHECK(list[2].height == 1080);
  CHECK_FALSE(list[2].user);
  CHECK(list[3].id == "meus/meu");  // os do utilizador vêm no fim
  CHECK(list[3].user);
  CHECK(list[3].category == "Os meus presets");  // sem preset.json
  CHECK(list[3].description.empty());
}

TEST_CASE("pastas que não são presets, ou que o motor não lê, ficam de fora sem estragar o resto") {
  TempDir w;
  const fs::path lib = w.dir / "biblioteca";
  makePreset(lib, "bom", "Bom", R"({"category":"Oráculos"})");
  write(lib / "partido" / "scene.json", "{");
  write(lib / "sem-cena" / "preset.json", R"({"category":"Oráculos"})");
  write(lib / "Maiúsculas" / "scene.json", "{}");
  makePreset(lib, "meta-estragada", "Meta", "{ não é json");
  PresetLibrary library(lib, w.dir / "nao-existe");
  const auto list = library.list();
  REQUIRE(list.size() == 2);
  CHECK(list[0].id == "biblioteca/bom");
  CHECK(list[1].id == "biblioteca/meta-estragada");  // o preset.json ilegível só perde a categoria
  CHECK(list[1].category == "Outros");
  CHECK(PresetLibrary(w.dir / "nada", w.dir / "nem-isto").list().empty());
}

TEST_CASE("dirOf e read só aceitam ids do catálogo") {
  TempDir w;
  const fs::path lib = w.dir / "biblioteca";
  makePreset(lib, "barra", "Barra");
  write(w.dir / "segredo" / "scene.json", "{}");
  PresetLibrary library(lib, w.dir / "presets");
  CHECK(library.dirOf("biblioteca/barra") == lib / "barra");
  CHECK(parseScene(library.read("biblioteca/barra")).name == "Barra");
  CHECK(status([&] { library.dirOf("biblioteca/nao-existe"); }) == 404);
  CHECK(status([&] { library.dirOf("meus/barra"); }) == 404);
  CHECK(status([&] { library.dirOf("biblioteca/../segredo"); }) == 400);
  CHECK(status([&] { library.dirOf("../segredo"); }) == 400);
  CHECK(status([&] { library.dirOf("biblioteca\\barra"); }) == 400);
  CHECK(status([&] { library.dirOf("fora/barra"); }) == 400);
  CHECK(status([&] { library.dirOf(""); }) == 400);
}

TEST_CASE("criar a partir de um preset copia a cena e as imagens, com id e nome novos") {
  TempDir w;
  const fs::path lib = w.dir / "biblioteca";
  makePreset(lib, "barra", "Barra", R"({"category":"Oráculos"})");
  write(lib / "barra" / "assets" / "logo.png", "PNG");
  PresetLibrary library(lib, w.dir / "presets");
  SceneStore store(w.dir);
  const std::string id = store.createFromPreset(library.dirOf("biblioteca/barra"), "Oráculo do Jogo");
  CHECK(id == "oraculo-do-jogo");
  const Scene scene = parseScene(store.read(id));
  CHECK(scene.id == id);
  CHECK(scene.name == "Oráculo do Jogo");
  CHECK(scene.nodes.size() == 2);
  CHECK(scene.fields.size() == 1);
  CHECK(fs::exists(w.dir / "cenas" / id / "assets" / "logo.png"));
  CHECK_FALSE(fs::exists(w.dir / "cenas" / id / "preset.json"));  // a ficha do preset não vai para a cena
  // O preset fica como estava e dá quantas cenas se quiser.
  CHECK(parseScene(library.read("biblioteca/barra")).name == "Barra");
  CHECK(store.createFromPreset(library.dirOf("biblioteca/barra"), "Oráculo do Jogo") == "oraculo-do-jogo-2");
  // Sem nome, a cena fica com o do preset.
  CHECK(parseScene(store.read(store.createFromPreset(library.dirOf("biblioteca/barra"), ""))).name == "Barra");
}

TEST_CASE("criar a partir de um preset que o motor não lê não deixa nada para trás") {
  TempDir w;
  fs::create_directories(w.dir / "mau");
  write(w.dir / "mau" / "scene.json", R"({"format":"smartcg.scene","version":1,"id":"x","nodes":[{"id":"a","kind":"círculo"}]})");
  SceneStore store(w.dir);
  CHECK(status([&] { store.createFromPreset(w.dir / "mau", "Mau"); }) == 422);
  CHECK(status([&] { store.createFromPreset(w.dir / "nao-existe", "X"); }) == 404);
  CHECK(status([&] { store.createFromPreset(w.dir / "mau", std::string(500, 'a')); }) == 400);
  const bool clean = !fs::exists(w.dir / "cenas") || fs::is_empty(w.dir / "cenas");
  CHECK(clean);
}

TEST_CASE("todos os presets da biblioteca que se instala são lidos pelo motor, com nomes e categorias") {
  PresetLibrary library(BIBLIOTECA_DIR, fs::path(BIBLIOTECA_DIR) / "nao-existe");
  const auto list = library.list();
  CHECK(list.size() >= 16);
  std::size_t folders = 0;
  for (const auto& entry : fs::directory_iterator(BIBLIOTECA_DIR))
    if (entry.is_directory()) folders++;
  CHECK(list.size() == folders);  // nenhuma pasta ficou de fora por ter erros
  for (const auto& preset : list) {
    CAPTURE(preset.id);
    CHECK_FALSE(preset.name.empty());
    CHECK_FALSE(preset.description.empty());
    CHECK(preset.category != "Outros");
    CHECK(preset.width == 1920);
    CHECK(preset.height == 1080);
    const Scene scene = parseScene(library.read(preset.id));
    CHECK_FALSE(scene.nodes.empty());
    CHECK_FALSE(scene.fields.empty());
    for (const auto& node : scene.nodes) CHECK(node.kind != NodeKind::Image);  // nada que dependa de ficheiros
  }
}

TEST_CASE("nos presets da biblioteca a entrada acaba em repouso e a saída começa em repouso") {
  PresetLibrary library(BIBLIOTECA_DIR, fs::path(BIBLIOTECA_DIR) / "nao-existe");
  for (const auto& preset : library.list()) {
    CAPTURE(preset.id);
    const Scene scene = parseScene(library.read(preset.id));
    CHECK(scene.in.duration > 0);
    CHECK(scene.out.duration > 0);
    for (const Node& node : scene.nodes) {
      CAPTURE(node.id);
      const Pose end = poseOf(scene, node.id, SegmentKind::In, scene.in.duration);
      CHECK(end.opacity == doctest::Approx(1)); CHECK(end.offsetX == doctest::Approx(0)); CHECK(end.offsetY == doctest::Approx(0));
      CHECK(end.scale == doctest::Approx(1));
      CHECK(end.clipLeft == 0); CHECK(end.clipRight == 0); CHECK(end.clipTop == 0); CHECK(end.clipBottom == 0);
      const Pose start = poseOf(scene, node.id, SegmentKind::Out, 0);
      CHECK(start.opacity == doctest::Approx(1)); CHECK(start.offsetX == doctest::Approx(0)); CHECK(start.offsetY == doctest::Approx(0));
      CHECK(start.clipLeft == 0); CHECK(start.clipRight == 0); CHECK(start.clipTop == 0); CHECK(start.clipBottom == 0);
      // E no fim da saída não fica nada à vista (senão o grafismo desaparecia de repente).
      const Pose gone = poseOf(scene, node.id, SegmentKind::Out, scene.out.duration);
      const bool hidden = gone.opacity <= 0 || gone.clipLeft >= 1 || gone.clipRight >= 1 || gone.clipTop >= 1 || gone.clipBottom >= 1;
      CHECK(hidden);
    }
  }
}

TEST_CASE("nos presets da biblioteca o ciclo fecha sem salto e o texto que corre tem janela") {
  PresetLibrary library(BIBLIOTECA_DIR, fs::path(BIBLIOTECA_DIR) / "nao-existe");
  int withLoop = 0, withMarquee = 0;
  for (const auto& preset : library.list()) {
    CAPTURE(preset.id);
    const Scene scene = parseScene(library.read(preset.id));
    if (!scene.loop.tracks.empty()) {
      withLoop++;
      CHECK(scene.loop.duration > 0);
      for (const TrackBinding& binding : scene.loop.tracks) {
        CAPTURE(binding.node);
        const auto& keys = binding.track.keys();
        REQUIRE(keys.size() >= 2);
        CHECK(keys.front().t == doctest::Approx(0));
        CHECK(keys.back().t == doctest::Approx(scene.loop.duration));       // a pista cobre o ciclo todo
        CHECK(keys.front().v == doctest::Approx(keys.back().v));            // e acaba onde começou
      }
      // Dois ciclos seguidos dão a mesma pose no mesmo ponto da volta.
      for (const Node& node : scene.nodes)
        for (double t : {0.0, 1.3, 5.7, 9.9}) {
          const Pose a = poseOf(scene, node.id, SegmentKind::Hold, 0, t), b = poseOf(scene, node.id, SegmentKind::Hold, 0, t + scene.loop.duration);
          CHECK(a.opacity == doctest::Approx(b.opacity)); CHECK(a.offsetX == doctest::Approx(b.offsetX)); CHECK(a.offsetY == doctest::Approx(b.offsetY));
        }
    }
    for (const Node& node : scene.nodes)
      if (node.marquee > 0) {
        withMarquee++;
        CHECK(node.kind == NodeKind::Text);
        CHECK(node.maxWidth > 0);
      }
  }
  CHECK(withLoop >= 1);
  CHECK(withMarquee >= 1);
}
