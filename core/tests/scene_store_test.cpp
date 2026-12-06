#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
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
std::size_t count(const fs::path& dir) {
  if (!fs::exists(dir)) return 0;
  return static_cast<std::size_t>(std::distance(fs::directory_iterator(dir), fs::directory_iterator()));
}
}  // namespace

TEST_CASE("uma cena nova é uma cena vazia que o motor lê") {
  TempDir w; SceneStore store(w.dir);
  const std::string id = store.create("Oráculo de Sábado", 1920, 1080);
  CHECK(id == "oraculo-de-sabado");
  const Scene scene = parseScene(store.read(id));
  CHECK(scene.id == id); CHECK(scene.name == "Oráculo de Sábado"); CHECK(scene.width == 1920); CHECK(scene.height == 1080);
  CHECK(scene.nodes.empty()); CHECK(scene.fields.empty());
  CHECK(store.create("Oráculo de Sábado", 3840, 2160) == "oraculo-de-sabado-2");
  CHECK(parseScene(store.read("oraculo-de-sabado-2")).width == 3840);
  CHECK(status([&] { store.create("  ", 1920, 1080); }) == 400);
  CHECK(status([&] { store.create("Pequena", 8, 8); }) == 400);
  CHECK(status([&] { store.create("Enorme", 99999, 1080); }) == 400);
  CHECK(count(w.dir / "cenas") == 2);
}

TEST_CASE("gravar guarda tudo o que vem, valida primeiro e acerta o id pela pasta") {
  TempDir w; SceneStore store(w.dir);
  const std::string id = store.create("Barra", 1920, 1080);
  const std::string edited = R"j({"format":"smartcg.scene","version":1,"id":"outro-id","name":"Barra","width":1920,"height":1080,"fields":[],
    "nodes":[{"id":"b","kind":"rect","x":1,"y":2,"width":3,"height":4,"editor":{"in":{"preset":"slide-up","duration":0.4}}}],"notas":"do editor"})j";
  store.save(id, edited);
  const json saved = json::parse(store.read(id));
  CHECK(saved["id"] == id);                                           // o id é o da pasta
  CHECK(saved["nodes"][0]["editor"]["in"]["preset"] == "slide-up");   // o que o motor não usa fica guardado
  CHECK(saved["notas"] == "do editor");
  CHECK(parseScene(store.read(id)).nodes.size() == 1);
  CHECK(count(w.dir / "cenas" / id) == 1);                            // sem ficheiros temporários

  // Uma cena que o motor não leria não se grava, e a que lá estava fica.
  CHECK(status([&] { store.save(id, "{"); }) == 422);
  CHECK(status([&] { store.save(id, R"({"format":"smartcg.scene","version":1,"id":"x","nodes":[{"id":"a","kind":"círculo"}]})"); }) == 422);
  CHECK(json::parse(store.read(id))["nodes"][0]["x"] == 1);
  CHECK(status([&] { store.save("nao-existe", edited); }) == 404);
}

TEST_CASE("mudar o nome mexe só no nome") {
  TempDir w; SceneStore store(w.dir);
  const std::string id = store.create("Barra", 1920, 1080);
  store.save(id, R"({"format":"smartcg.scene","version":1,"id":"barra","name":"Barra","nodes":[{"id":"b","kind":"rect","editor":{"k":1}}]})");
  store.rename(id, "Barra larga");
  const json saved = json::parse(store.read(id));
  CHECK(saved["name"] == "Barra larga"); CHECK(saved["id"] == "barra"); CHECK(saved["nodes"][0]["editor"]["k"] == 1);
  CHECK(fs::exists(w.dir / "cenas" / "barra"));
  CHECK(status([&] { store.rename(id, ""); }) == 400);
  CHECK(status([&] { store.rename("nao-existe", "X"); }) == 404);
}

TEST_CASE("duplicar copia a pasta inteira, com as imagens, e dá um id novo") {
  TempDir w; SceneStore store(w.dir);
  const std::string id = store.create("Barra", 1920, 1080);
  fs::create_directories(w.dir / "cenas" / id / "assets");
  std::ofstream(w.dir / "cenas" / id / "assets" / "logo.png", std::ios::binary) << "png";
  const std::string copy = store.duplicate(id);
  CHECK(copy == "barra-copia");
  const json saved = json::parse(store.read(copy));
  CHECK(saved["id"] == copy); CHECK(saved["name"] == "Barra (cópia)");
  CHECK(fs::exists(w.dir / "cenas" / copy / "assets" / "logo.png"));
  CHECK(store.duplicate(id) == "barra-copia-2");
  CHECK(status([&] { store.duplicate("nao-existe"); }) == 404);
}

TEST_CASE("apagar uma cena manda-a para o lixo") {
  TempDir w; SceneStore store(w.dir);
  const std::string id = store.create("Barra", 1920, 1080);
  store.remove(id);
  CHECK_FALSE(fs::exists(w.dir / "cenas" / id)); CHECK(count(w.dir / "lixo") == 1);
  CHECK(status([&] { store.remove(id); }) == 404);
  CHECK(status([&] { store.read(id); }) == 404);
}

TEST_CASE("ids de cena que tentam sair da pasta são recusados") {
  TempDir w; SceneStore store(w.dir);
  store.create("Barra", 1920, 1080);
  std::ofstream(w.dir / "segredo.json") << "{}";
  for (const char* bad : {"..", "../..", "barra/..", "", "a\\b", "barra/../../segredo", "c:"}) {
    CAPTURE(bad);
    CHECK(status([&] { store.read(bad); }) >= 400);
    CHECK(status([&] { store.remove(bad); }) >= 400);
    CHECK(status([&] { store.duplicate(bad); }) >= 400);
    CHECK(status([&] { store.rename(bad, "X"); }) >= 400);
    CHECK(status([&] { store.save(bad, "{}"); }) >= 400);
  }
  CHECK(fs::exists(w.dir / "segredo.json")); CHECK(fs::exists(w.dir / "cenas" / "barra"));
}

TEST_CASE("se o disco recusar, gravar falha com 500 e a cena fica como estava") {
  TempDir w;
  bool refuse = false;
  SceneStore store(w.dir, [&](const fs::path& file, const std::string& text) {
    if (refuse) return false;
    std::ofstream(file, std::ios::binary) << text;
    return true;
  });
  const std::string id = store.create("Barra", 1920, 1080);
  refuse = true;
  CHECK(status([&] { store.save(id, R"({"format":"smartcg.scene","version":1,"id":"barra","name":"Outra","nodes":[]})"); }) == 500);
  CHECK(status([&] { store.create("Nova", 1920, 1080); }) == 500);
  refuse = false;
  CHECK(json::parse(store.read(id))["name"] == "Barra");
  CHECK(count(w.dir / "cenas") == 1);   // a que não se conseguiu criar não fica a meio
}
