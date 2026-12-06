#include <doctest/doctest.h>

#include <chrono>
#include <thread>

#include "engine_helpers.h"
#include "scene_library.h"

using namespace smartcg;

TEST_CASE("biblioteca de cenas") {
  TempWorkspace ws; ws.copyExample();
  SceneLibrary lib(ws.path() / "cenas");
  CHECK(lib.ids() == std::vector<std::string>{"oraculo-de-exemplo"});
  CHECK(lib.load("oraculo-de-exemplo")->width == 1920); CHECK(lib.load("nao-existe") == nullptr);
  ws.write("cenas/estragada/scene.json", "{"); CHECK_THROWS_AS(lib.load("estragada"), SceneError);
}

TEST_CASE("a pasta dá o id; a cena é relida quando o ficheiro muda; ids perigosos não saem da pasta") {
  TempWorkspace ws;
  SceneLibrary lib(ws.path() / "cenas");
  CHECK(lib.ids().empty());                                                         // a pasta ainda nem existe
  ws.write("cenas/b-marcador/scene.json", sceneWith(R"("name":"Marcador","nodes":[])"));
  ws.write("cenas/a-oraculo/scene.json", sceneWith(R"("nodes":[])"));
  ws.write("cenas/sem-cena/leia-me.txt", "esta pasta não tem scene.json");
  CHECK(lib.ids() == std::vector<std::string>{"a-oraculo", "b-marcador"});          // por ordem, só as que têm scene.json
  auto first = lib.load("a-oraculo");
  CHECK(first->id == "a-oraculo");                                                  // o id é o nome da pasta, não o que vem no ficheiro
  CHECK(lib.load("a-oraculo") == first);                                            // sem mudanças, a mesma cena em memória
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));                     // para a data do ficheiro mudar de certeza
  ws.write("cenas/a-oraculo/scene.json", sceneWith(R"("width":1280,"height":720,"nodes":[])"));
  CHECK(lib.load("a-oraculo")->width == 1280);
  CHECK(lib.load("../cenas/a-oraculo") == nullptr); CHECK(lib.load("") == nullptr);
  CHECK(lib.dirOf("a-oraculo") == ws.path() / "cenas" / "a-oraculo");
}
