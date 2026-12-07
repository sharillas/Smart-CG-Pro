#include <doctest/doctest.h>

#include "engine_config.h"

using namespace smartcg;

TEST_CASE("argumentos") {
  auto c = parseArgs({"--workspace", "C:/w", "--output", "display:1:fill", "--output", "display:2:key", "--port", "5800"});
  CHECK(c.port == 5800); REQUIRE(c.outputs.size() == 2); CHECK(c.outputs[1].content == OutputContent::Key);
  CHECK(parseArgs({"--workspace", "C:/w"}).outputs.empty());            // decide-se depois: definicoes.json ou null:50
  CHECK(parseArgs({"--workspace", "C:/w", "--output", "null:25"}).outputs.at(0).null);
  CHECK_THROWS(parseArgs({})); CHECK_THROWS(parseArgs({"--workspace", "C:/w", "--output", "display:1:chave"}));
}

TEST_CASE("argumentos: valores por omissão e opções simples") {
  auto c = parseArgs({"--workspace", "C:/w"});
  CHECK(c.port == 5700); CHECK(c.width == 1920); CHECK(c.height == 1080); CHECK_FALSE(c.warp); CHECK(c.restore); CHECK_FALSE(c.versionOnly);
  auto d = parseArgs({"--workspace", "C:/w", "--warp", "--no-restore", "--width", "1280", "--height", "720", "--output", "null:59.94"});
  CHECK(d.warp); CHECK_FALSE(d.restore); CHECK(d.width == 1280); CHECK(d.height == 720);
  CHECK(d.outputs.at(0).nullFps == doctest::Approx(59.94)); CHECK(d.outputs.at(0).display == 0);
  CHECK(parseArgs({"--version"}).versionOnly);                                          // não precisa de pasta de trabalho
  CHECK(parseArgs({"--workspace", "C:/w", "--output", "display:3:fill-straight"}).outputs.at(0).display == 3);
}

TEST_CASE("argumentos errados dizem o que está mal") {
  auto bad = [](const QStringList& args, const char* what) { CHECK_THROWS_WITH_AS(parseArgs(args), doctest::Contains(what), std::invalid_argument); };
  bad({}, "--workspace");
  bad({"--workspace"}, "--workspace");                                  // falta o valor
  bad({"--workspace", "C:/w", "--port", "abc"}, "--port");
  bad({"--workspace", "C:/w", "--port", "70000"}, "--port");
  bad({"--workspace", "C:/w", "--width", "8"}, "--width");
  bad({"--workspace", "C:/w", "--output", "display:0:fill"}, "--output");
  bad({"--workspace", "C:/w", "--output", "null:0"}, "--output");
  bad({"--workspace", "C:/w", "--output", "sdi:1"}, "--output");
  bad({"--workspace", "C:/w", "--voar"}, "--voar");
}

TEST_CASE("--output sdi e --list-sdi") {
  auto c = parseArgs({"--workspace", "x", "--output", "sdi:2:1080i50:internal"});
  REQUIRE(c.outputs.size() == 1); CHECK(c.outputs[0].sdi); CHECK_FALSE(c.outputs[0].null);
  CHECK(c.outputs[0].sdiSpec.device == 2); CHECK(c.outputs[0].sdiSpec.format == "1080i50"); CHECK(c.outputs[0].sdiSpec.keyer == KeyerMode::Internal);
  const auto d = parseArgs({"--workspace", "x", "--output", "sdi:1:1080p50"}).outputs.at(0);
  CHECK(d.sdi); CHECK(d.sdiSpec.keyer == KeyerMode::External); CHECK(d.sdiSpec.queue == 3); CHECK_FALSE(d.sdiSpec.straight);
  CHECK(parseArgs({"--workspace", "x", "--output", "sdi:1:720p5994:external"}).outputs.at(0).sdiSpec.format == "720p5994");
  auto bad = [](const QStringList& args, const char* what) { CHECK_THROWS_WITH_AS(parseArgs(args), doctest::Contains(what), std::invalid_argument); };
  bad({"--workspace", "x", "--output", "sdi:1:4k"}, "4k");
  bad({"--workspace", "x", "--output", "sdi:0:1080p50"}, "placa");
  bad({"--workspace", "x", "--output", "sdi:1:1080p50:ambos"}, "external");
  bad({"--workspace", "x", "--output", "sdi:1"}, "sdi:");
  CHECK(parseArgs({"--list-sdi"}).listSdiOnly);                           // não precisa de pasta de trabalho
  CHECK_FALSE(parseArgs({"--workspace", "x"}).listSdiOnly);
}

TEST_CASE("--library: a pasta dos presets instalados") {
  CHECK(parseArgs({"--workspace", "C:/w"}).library.empty());            // por omissão: a pasta biblioteca ao lado do programa
  CHECK(parseArgs({"--workspace", "C:/w", "--library", "D:/lib"}).library == std::filesystem::path(L"D:/lib"));
  CHECK_THROWS_WITH_AS(parseArgs({"--workspace", "C:/w", "--library"}), doctest::Contains("--library"), std::invalid_argument);
}
