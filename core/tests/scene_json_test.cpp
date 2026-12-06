#include <doctest/doctest.h>

#include "helpers.h"

using namespace smartcg;

TEST_CASE("lê a cena de exemplo") {
  Scene s = parseScene(readFile(EXEMPLOS_DIR "/cenas/oraculo-de-exemplo/scene.json"));
  CHECK(s.id == "oraculo-de-exemplo"); CHECK(s.width == 1920); CHECK(s.defaultLayer == 10);
  REQUIRE(s.nodes.size() == 4);                    // barra, faixa, nome, cargo
  CHECK(s.nodes[0].kind == NodeKind::Rect); CHECK(s.nodes[0].fill.b == doctest::Approx(0x5B / 255.0));
  CHECK(s.nodes[2].field == "f0"); CHECK(s.in.duration == doctest::Approx(0.4));
  CHECK(parseScene(serializeScene(s)).nodes.size() == 4);   // ida e volta
}

TEST_CASE("a ida e volta conserva nós, campos e animações") {
  Scene a = *exampleScene();
  Scene b = parseScene(serializeScene(a));
  CHECK(b.name == a.name); CHECK(b.fields.size() == a.fields.size()); CHECK(b.fields[0].defaultValue == a.fields[0].defaultValue);
  CHECK(b.nodes[2].text == a.nodes[2].text); CHECK(b.nodes[2].fontWeight == 700); CHECK(b.nodes[0].radius == doctest::Approx(18));
  REQUIRE(b.in.tracks.size() == a.in.tracks.size()); CHECK(b.out.duration == doctest::Approx(a.out.duration));
  CHECK(b.in.tracks[0].track.at(0.2) == doctest::Approx(a.in.tracks[0].track.at(0.2)));
}

TEST_CASE("recusa cenas erradas, dizendo onde") {
  auto bad = [](const std::string& json, const char* where) { CHECK_THROWS_WITH_AS(parseScene(json), doctest::Contains(where), SceneError); };
  bad(R"({"format":"outra"})", "format");
  bad(R"({"format":"smartcg.scene","version":2})", "version");
  bad(sceneWith(R"("width":8)"), "width");                               // limites 16..16384
  bad(sceneWithNodes(R"({"id":"a","kind":"rect"},{"id":"a","kind":"rect"})"), "id");      // ids repetidos
  bad(sceneWithNodes(R"({"id":"t","kind":"text","field":"f9"})"), "f9");                   // campo inexistente
  bad(sceneWithNodes(R"({"id":"i","kind":"image","file":"../fora.png"})"), "file");        // sai da pasta
  bad(sceneWithNodes(R"({"id":"r","kind":"rect","fill":"azul"})"), "fill");
  bad("isto não é json", "JSON");
  bad("[1,2,3]", "objeto");
  bad(sceneWithNodes(R"({"id":"r","kind":"triangulo"})"), "kind");
  bad(sceneWithNodes(R"({"id":"r","kind":"rect","x":"muito"})"), "x");
  bad(sceneWithNodes(R"({"id":"i","kind":"image","file":"C:/fora.png"})"), "file");
  bad(sceneWith(R"("segments":{"in":{"duration":1,"tracks":[{"node":"fantasma","property":"opacity","keys":[{"t":0,"v":0}]}]}})"), "fantasma");
  bad(sceneWith(R"("segments":{"in":{"duration":1,"tracks":[{"node":"*","property":"opacity","keys":[{"t":1,"v":0},{"t":0,"v":1}]}]}})"), "keys");
}

TEST_CASE("cores") {
  CHECK(parseColor("#FFFFFF").r == doctest::Approx(1.0)); CHECK(parseColor("#FFFFFF").a == doctest::Approx(1.0));
  CHECK(parseColor("#3fc1f280").a == doctest::Approx(128 / 255.0));
  CHECK_THROWS_AS(parseColor("3FC1F2"), SceneError); CHECK_THROWS_AS(parseColor("#3FC1"), SceneError); CHECK_THROWS_AS(parseColor("#GGGGGG"), SceneError);
}

TEST_CASE("a cena mínima usa os valores por omissão") {
  Scene s = parseScene(sceneWith(R"("nodes":[])"));
  CHECK(s.width == 1920); CHECK(s.height == 1080); CHECK(s.defaultLayer == 10); CHECK(s.in.duration == doctest::Approx(0.0));
}
