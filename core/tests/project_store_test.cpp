#include <doctest/doctest.h>
#include <smartcg/core/project_store.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <functional>

using namespace smartcg;
namespace fs = std::filesystem;

namespace {
// Uma pasta de trabalho vazia, apagada no fim do teste.
struct Workspace {
  fs::path dir;
  Workspace() {
    static std::atomic<int> n{0};
    dir = fs::temp_directory_path() / ("smartcg-store-" + std::to_string(std::hash<std::string>{}(__FILE__) % 100000) + "-" +
                                       std::to_string(static_cast<long long>(std::chrono::steady_clock::now().time_since_epoch().count())) + "-" + std::to_string(n++));
    fs::create_directories(dir);
  }
  ~Workspace() { std::error_code ec; fs::remove_all(dir, ec); }
};
int status(const std::function<void()>& f) {
  try { f(); } catch (const RundownError& e) { return e.status(); }
  return 200;
}
void put(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary) << text;
}
std::size_t count(const fs::path& dir) {
  if (!fs::exists(dir)) return 0;
  return static_cast<std::size_t>(std::distance(fs::directory_iterator(dir), fs::directory_iterator()));
}
}  // namespace

TEST_CASE("uma pasta de trabalho nova não tem projetos") {
  Workspace w;
  CHECK(ProjectStore(w.dir).list().empty());
}

TEST_CASE("criar um projeto dá-lhe uma pasta com nome seguro e um alinhamento vazio") {
  Workspace w; ProjectStore store(w.dir);
  const std::string id = store.createProject("Gala de Sábado");
  CHECK(id == "gala-de-sabado");
  CHECK(fs::exists(w.dir / "projetos" / id / "projeto.json"));
  const auto projects = store.list();
  REQUIRE(projects.size() == 1); CHECK(projects[0].name == "Gala de Sábado");
  REQUIRE(projects[0].rundowns.size() == 1);
  CHECK(projects[0].rundowns[0].id == "alinhamento"); CHECK(projects[0].rundowns[0].name == "Alinhamento"); CHECK(projects[0].rundowns[0].items == 0);
  CHECK(store.load(id, "alinhamento").items.empty());
}

TEST_CASE("dois projetos com o mesmo nome ficam em pastas diferentes") {
  Workspace w; ProjectStore store(w.dir);
  CHECK(store.createProject("Gala") == "gala"); CHECK(store.createProject("Gala") == "gala-2"); CHECK(store.createProject("GALA!") == "gala-3");
  CHECK(store.createRundown("gala", "Alinhamento") == "alinhamento-2");
}

TEST_CASE("mudar o nome não muda a pasta") {
  Workspace w; ProjectStore store(w.dir);
  const std::string id = store.createProject("Gala");
  store.renameProject(id, "Gala 2026"); store.renameRundown(id, "alinhamento", "Sábado");
  const auto projects = store.list();
  CHECK(projects[0].id == "gala"); CHECK(projects[0].name == "Gala 2026");
  CHECK(projects[0].rundowns[0].id == "alinhamento"); CHECK(projects[0].rundowns[0].name == "Sábado");
}

TEST_CASE("gravar e ler um alinhamento") {
  Workspace w; ProjectStore store(w.dir);
  const std::string id = store.createProject("Gala");
  Rundown r = store.load(id, "alinhamento");
  addItem(r, {.scene = "oraculo", .layer = 10, .fields = {{"f0", "Ana"}}}, "", 20);
  store.save(id, "alinhamento", r);
  const Rundown lido = ProjectStore(w.dir).load(id, "alinhamento");
  REQUIRE(lido.items.size() == 1); CHECK(lido.items[0].fields.at("f0") == "Ana"); CHECK(lido.name == "Alinhamento");
  CHECK(store.list()[0].rundowns[0].items == 1);
  CHECK(count(w.dir / "projetos" / id / "alinhamentos") == 1);  // não ficam ficheiros temporários
}

TEST_CASE("duplicar um alinhamento copia os itens") {
  Workspace w; ProjectStore store(w.dir);
  const std::string id = store.createProject("Gala");
  Rundown r = store.load(id, "alinhamento");
  addItem(r, {.scene = "oraculo", .layer = 10, .fields = {{"f0", "Ana"}}}, "", 20);
  store.save(id, "alinhamento", r);
  const std::string copia = store.duplicateRundown(id, "alinhamento");
  CHECK(copia == "alinhamento-copia");
  const Rundown lido = store.load(id, copia);
  CHECK(lido.name == "Alinhamento (cópia)"); REQUIRE(lido.items.size() == 1); CHECK(lido.items[0].id == "i1");
}

TEST_CASE("apagar manda para o lixo, não destrói") {
  Workspace w; ProjectStore store(w.dir);
  const std::string id = store.createProject("Gala");
  store.createRundown(id, "Domingo");
  store.deleteRundown(id, "domingo");
  CHECK_FALSE(store.exists(id, "domingo")); CHECK(count(w.dir / "lixo") == 1);
  store.deleteProject(id);
  CHECK(store.list().empty()); CHECK(count(w.dir / "lixo") == 2);
  CHECK(status([&] { store.deleteProject(id); }) == 404);
  // Apagar duas coisas com o mesmo nome no mesmo segundo não perde nenhuma.
  store.createProject("Gala"); store.deleteProject("gala"); store.createProject("Gala"); store.deleteProject("gala");
  CHECK(count(w.dir / "lixo") == 4);
}

TEST_CASE("ids que tentam sair da pasta são recusados") {
  Workspace w; ProjectStore store(w.dir);
  store.createProject("Gala");
  put(w.dir / "segredo.json", "{}");
  for (const char* bad : {"..", "../..", "gala/..", "", "Gala", "a\\b", "gala/../../segredo"}) {
    CHECK(status([&] { store.load(bad, "alinhamento"); }) >= 400);
    CHECK(status([&] { store.load("gala", bad); }) >= 400);
    CHECK(status([&] { store.deleteProject(bad); }) >= 400);
    CHECK(status([&] { store.deleteRundown("gala", bad); }) >= 400);
    CHECK(status([&] { store.save("gala", bad, Rundown{}); }) >= 400);
    CHECK(status([&] { store.createRundown(bad, "X"); }) >= 400);
  }
  CHECK(fs::exists(w.dir / "segredo.json")); CHECK(fs::exists(w.dir / "projetos" / "gala"));
}

TEST_CASE("o que não existe dá 404, nomes vazios dão 400") {
  Workspace w; ProjectStore store(w.dir);
  store.createProject("Gala");
  CHECK(status([&] { store.load("outro", "alinhamento"); }) == 404);
  CHECK(status([&] { store.load("gala", "outro"); }) == 404);
  CHECK(status([&] { store.save("gala", "outro", Rundown{}); }) == 404);
  CHECK(status([&] { store.renameRundown("gala", "outro", "X"); }) == 404);
  CHECK(status([&] { store.createProject("   "); }) == 400);
  CHECK(status([&] { store.createRundown("gala", ""); }) == 400);
  CHECK(status([&] { store.renameProject("gala", std::string(kMaxNameBytes + 1, 'a')); }) == 400);
}

TEST_CASE("um ficheiro estragado aparece na lista com o motivo e não se abre") {
  Workspace w; ProjectStore store(w.dir);
  store.createProject("Gala");
  put(w.dir / "projetos" / "gala" / "alinhamentos" / "partido.json", "{ isto não é json");
  put(w.dir / "projetos" / "gala" / "alinhamentos" / "notas.txt", "não é um alinhamento");
  put(w.dir / "projetos" / "Pasta Estranha" / "projeto.json", "{}");
  put(w.dir / "projetos" / "sem-ficheiro" / "alinhamentos" / "a.json", rundownJson(Rundown{.name = "A"}));
  const auto projects = store.list();
  REQUIRE(projects.size() == 2);  // a pasta com nome que não é um id fica de fora
  CHECK(projects[0].id == "gala"); REQUIRE(projects[0].rundowns.size() == 2);
  CHECK(projects[0].rundowns[1].id == "partido"); CHECK_FALSE(projects[0].rundowns[1].error.empty());
  CHECK(projects[1].id == "sem-ficheiro"); CHECK(projects[1].name == "sem-ficheiro");  // sem projeto.json, o nome é o da pasta
  CHECK(status([&] { store.load("gala", "partido"); }) == 422);
}

TEST_CASE("se o disco recusar, a gravação falha com 500 e o que estava fica") {
  Workspace w;
  bool refuse = false;
  ProjectStore store(w.dir, [&](const fs::path& file, const std::string& text) {
    if (refuse) return false;
    std::ofstream(file, std::ios::binary) << text;
    return true;
  });
  const std::string id = store.createProject("Gala");
  refuse = true;
  Rundown r; addItem(r, {.scene = "oraculo", .layer = 10}, "", 20);
  CHECK(status([&] { store.save(id, "alinhamento", r); }) == 500);
  CHECK(status([&] { store.createProject("Outro"); }) == 500);
  refuse = false;
  CHECK(store.load(id, "alinhamento").items.empty());
  CHECK(store.list().size() == 1);  // o projeto que não se conseguiu criar não fica a meio
}
