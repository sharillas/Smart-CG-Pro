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

TEST_CASE("o que o editor acrescenta: elipse, nome, visível, largura máxima e recortes") {
  const Scene s = parseScene(sceneWith(R"j("nodes":[
    {"id":"bola","kind":"ellipse","name":"Bola","x":10,"y":20,"width":30,"height":40,"fill":"#FF0000"},
    {"id":"nome","kind":"text","text":"Ana","maxWidth":400,"visible":false,"editor":{"in":{"preset":"slide-up"}}},
    {"id":"barra","kind":"rect"}],
    "segments":{"in":{"duration":0.5,"tracks":[{"node":"barra","property":"clipRight","keys":[{"t":0,"v":1},{"t":0.5,"v":0}]}]},
                "out":{"duration":0.5,"tracks":[{"node":"*","property":"clipBottom","keys":[{"t":0,"v":0}]},{"node":"*","property":"clipTop","keys":[{"t":0,"v":0}]},
                                                {"node":"*","property":"clipLeft","keys":[{"t":0,"v":0}]}]}})j"));
  REQUIRE(s.nodes.size() == 3);
  CHECK(s.nodes[0].kind == NodeKind::Ellipse); CHECK(s.nodes[0].name == "Bola"); CHECK(s.nodes[0].visible); CHECK(s.nodes[0].fill.r == 1.0);
  CHECK(s.nodes[1].maxWidth == 400); CHECK_FALSE(s.nodes[1].visible); CHECK(s.nodes[1].name.empty());
  CHECK(s.nodes[2].visible); CHECK(s.nodes[2].maxWidth == 0);
  CHECK(s.in.tracks[0].property == Property::ClipRight); CHECK(s.out.tracks[0].property == Property::ClipBottom);
  CHECK(s.out.tracks[1].property == Property::ClipTop); CHECK(s.out.tracks[2].property == Property::ClipLeft);

  // Ida e volta: o que se escreve lê-se igual.
  const Scene again = parseScene(serializeScene(s));
  REQUIRE(again.nodes.size() == 3);
  CHECK(again.nodes[0].kind == NodeKind::Ellipse); CHECK(again.nodes[0].name == "Bola"); CHECK(again.nodes[0].width == 30);
  CHECK(again.nodes[1].maxWidth == 400); CHECK_FALSE(again.nodes[1].visible);
  CHECK(again.in.tracks[0].property == Property::ClipRight); CHECK(again.out.tracks[2].property == Property::ClipLeft);
}

TEST_CASE("o que o editor acrescenta também é validado") {
  const auto error = [](const std::string& nodes) -> std::string {
    try { parseScene(sceneWithNodes(nodes)); } catch (const SceneError& e) { return e.what(); }
    return "";
  };
  CHECK(error(R"({"id":"a","kind":"text","maxWidth":-1})").find("maxWidth") != std::string::npos);
  CHECK(error(R"({"id":"a","kind":"text","maxWidth":"larga"})").find("maxWidth") != std::string::npos);
  CHECK(error(R"({"id":"a","kind":"rect","visible":"sim"})").find("visible") != std::string::npos);
  CHECK(error(R"({"id":"a","kind":"rect","name":7})").find("name") != std::string::npos);
  CHECK(error(R"({"id":"a","kind":"circle"})").find("ellipse") != std::string::npos);   // a mensagem diz o que existe
  CHECK(error(R"({"id":"a","kind":"ellipse"})").empty());
  try {
    parseScene(sceneWith(R"("nodes":[{"id":"a","kind":"rect"}],"segments":{"in":{"duration":1,"tracks":[{"node":"a","property":"clipMiddle","keys":[{"t":0,"v":0}]}]}})"));
    FAIL("devia ter sido recusada");
  } catch (const SceneError& e) { CHECK(std::string(e.what()).find("clipLeft") != std::string::npos); }
}

TEST_CASE("o elemento video: ficheiro, loop, fim, volume, cadência e áudio") {
  const Scene s = parseScene(sceneWithNodes(R"({"id":"v","kind":"video","file":"assets/stinger.mov","x":0,"y":0,"width":1920,"height":1080,
      "loop":true,"end":"hide","volume":0.5,"fps":50,"audio":"assets/som.wav"},
      {"id":"w","kind":"video","file":"assets/seq/"})"));
  REQUIRE(s.nodes.size() == 2);
  const Node& v = s.nodes[0];
  CHECK(v.kind == NodeKind::Video); CHECK(v.file == "assets/stinger.mov"); CHECK(v.loop); CHECK(v.end == VideoEnd::Hide);
  CHECK(v.volume == 0.5); CHECK(v.fps == 50); CHECK(v.audio == "assets/som.wav");
  const Node& w = s.nodes[1];  // por omissão: sem loop, fica no último frame, volume 1, 25 fps, sem áudio indicado
  CHECK_FALSE(w.loop); CHECK(w.end == VideoEnd::Hold); CHECK(w.volume == 1); CHECK(w.fps == 25); CHECK(w.audio.empty());

  const Scene again = parseScene(serializeScene(s));  // ida e volta
  REQUIRE(again.nodes.size() == 2);
  CHECK(again.nodes[0].kind == NodeKind::Video); CHECK(again.nodes[0].loop); CHECK(again.nodes[0].end == VideoEnd::Hide);
  CHECK(again.nodes[0].volume == 0.5); CHECK(again.nodes[0].fps == 50); CHECK(again.nodes[0].audio == "assets/som.wav");
  CHECK(again.nodes[1].file == "assets/seq/"); CHECK(again.nodes[1].end == VideoEnd::Hold);
}

TEST_CASE("o elemento video também é validado") {
  const auto error = [](const std::string& node) -> std::string {
    try { parseScene(sceneWithNodes(node)); } catch (const SceneError& e) { return e.what(); }
    return "";
  };
  CHECK(error(R"({"id":"v","kind":"video"})").find("file") != std::string::npos);                                       // falta o ficheiro
  CHECK(error(R"({"id":"v","kind":"video","file":"../fora.mov"})").find("file") != std::string::npos);                  // não sai da pasta
  CHECK(error(R"({"id":"v","kind":"video","file":"a.mov","end":"parar"})").find("hold") != std::string::npos);         // diz o que existe
  CHECK(error(R"({"id":"v","kind":"video","file":"a.mov","volume":2})").find("volume") != std::string::npos);
  CHECK(error(R"({"id":"v","kind":"video","file":"a.mov","fps":0})").find("fps") != std::string::npos);
  CHECK(error(R"({"id":"v","kind":"video","file":"a.mov","fps":500})").find("fps") != std::string::npos);
  CHECK(error(R"({"id":"v","kind":"video","file":"a.mov","loop":"sim"})").find("loop") != std::string::npos);
  CHECK(error(R"({"id":"v","kind":"video","file":"a.mov","audio":"C:/som.wav"})").find("audio") != std::string::npos);
  CHECK(error(R"({"id":"v","kind":"video","file":"a.mov"})").empty());
}

TEST_CASE("o ciclo (segments.loop) e o texto que corre (marquee) lêem-se e guardam-se") {
  const Scene scene = parseScene(sceneWith(R"("nodes":[{"id":"t","kind":"text","text":"x","maxWidth":800,"marquee":120},{"id":"r","kind":"rect"}],
    "segments":{"loop":{"duration":8,"tracks":[{"node":"r","property":"opacity","keys":[{"t":0,"v":1},{"t":8,"v":1}]}]}})"));
  CHECK(scene.nodes[0].marquee == 120);
  CHECK(scene.nodes[1].marquee == 0);
  CHECK(scene.loop.duration == 8);
  CHECK(scene.loop.tracks.size() == 1);
  CHECK(scene.in.tracks.empty());
  const Scene again = parseScene(serializeScene(scene));
  CHECK(again.nodes[0].marquee == 120);
  CHECK(again.loop.duration == 8);
  CHECK(again.loop.tracks.size() == 1);
  // Uma cena sem nada disto não escreve nem uma coisa nem outra.
  const std::string plain = serializeScene(parseScene(sceneWithNodes(R"({"id":"t","kind":"text","text":"x"})")));
  CHECK(plain.find("loop") == std::string::npos);
  CHECK(plain.find("marquee") == std::string::npos);
}

TEST_CASE("o ciclo e o texto que corre também são validados") {
  const auto error = [](const std::string& fragment) -> std::string {
    try { parseScene(sceneWith(fragment)); } catch (const SceneError& e) { return e.what(); }
    return "";
  };
  const std::string text = R"("nodes":[{"id":"t","kind":"text","text":"x","maxWidth":800,"marquee":100}])";
  CHECK(error(text).empty());
  CHECK(error(R"("nodes":[{"id":"t","kind":"text","text":"x","marquee":100}])").find("maxWidth") != std::string::npos);  // sem janela não há por onde correr
  CHECK(error(R"("nodes":[{"id":"r","kind":"rect","maxWidth":800,"marquee":100}])").find("marquee") != std::string::npos);   // só texto
  CHECK(error(R"("nodes":[{"id":"t","kind":"text","text":"x","maxWidth":800,"marquee":-5}])").find("marquee") != std::string::npos);
  const std::string track = R"({"node":"*","property":"opacity","keys":[{"t":0,"v":1},{"t":5,"v":1}]})";
  CHECK(error(R"("nodes":[],"segments":{"loop":{"duration":0,"tracks":[)" + track + "]}}").find("loop") != std::string::npos);   // pistas sem duração
  CHECK(error(R"("nodes":[],"segments":{"loop":{"duration":3,"tracks":[)" + track + "]}}").find("loop") != std::string::npos);   // chaves além da duração
  CHECK(error(R"("nodes":[],"segments":{"loop":{"duration":5,"tracks":[)" + track + "]}}").empty());
  CHECK(error(R"("nodes":[],"segments":{"loop":{"duration":0,"tracks":[]}})").empty());                                          // sem ciclo é válido
}
