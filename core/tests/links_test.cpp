#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <smartcg/core/links.h>

using namespace smartcg;
using json = nlohmann::json;

namespace {

OscMessage osc(const std::string& address, std::vector<OscArg> args = {}) { return {address, std::move(args)}; }
OscArg num(int v) { OscArg a; a.type = OscArg::Type::Int; a.intValue = v; return a; }
OscArg real(float v) { OscArg a; a.type = OscArg::Type::Float; a.floatValue = v; return a; }
OscArg str(const std::string& v) { OscArg a; a.type = OscArg::Type::String; a.text = v; return a; }
OscArg flag(bool v) { OscArg a; a.type = v ? OscArg::Type::True : OscArg::Type::False; return a; }

std::vector<json> parsed(const std::vector<std::string>& actions) {
  std::vector<json> out;
  for (const std::string& a : actions) out.push_back(json::parse(a));
  return out;
}

}  // namespace

TEST_CASE("ligações: sem ficheiro nada escuta") {
  const LinksConfig c = parseLinks("{}");
  CHECK_FALSE(c.osc.enabled); CHECK_FALSE(c.rosstalk.enabled); CHECK_FALSE(c.tally.enabled);
  CHECK(c.osc.port == 5702); CHECK(c.rosstalk.port == 7788); CHECK(c.tally.port == 4003);
  CHECK(c.osc.bind == "127.0.0.1");
  CHECK(c.bindings.empty());
  CHECK(c.problems.empty());
}

TEST_CASE("ligações: ligar um leitor com porta e endereço") {
  const LinksConfig c = parseLinks(R"({"version":1,"osc":{"enabled":true,"port":9000,"bind":"0.0.0.0"},"rosstalk":{"enabled":true}})");
  CHECK(c.osc.enabled); CHECK(c.osc.port == 9000); CHECK(c.osc.bind == "0.0.0.0");
  CHECK(c.rosstalk.enabled); CHECK(c.rosstalk.port == 7788);
  CHECK_FALSE(c.tally.enabled);
  CHECK(c.problems.empty());
}

TEST_CASE("ligações: porta ou endereço que não servem desligam o leitor e dizem porquê") {
  const LinksConfig c = parseLinks(R"({"osc":{"enabled":true,"port":80},"rosstalk":{"enabled":true,"bind":"localhost"},"tally":{"enabled":true,"port":"x"}})");
  CHECK_FALSE(c.osc.enabled); CHECK_FALSE(c.rosstalk.enabled); CHECK_FALSE(c.tally.enabled);
  CHECK(c.problems.size() == 3);
}

TEST_CASE("ligações: texto que não é JSON lança, e um JSON que não é objeto também") {
  CHECK_THROWS_AS(parseLinks("isto nao e json"), std::invalid_argument);
  CHECK_THROWS_AS(parseLinks("[1,2]"), std::invalid_argument);
}

TEST_CASE("ligações: as três formas de 'quando' e as ações em objeto ou lista") {
  const LinksConfig c = parseLinks(R"({"bindings":[
    {"when":{"rosstalk":"gpi  1"},"do":{"command":"take"}},
    {"when":{"osc":"/botao/5"},"do":[{"command":"toggle","item":"i5"},{"command":"update","item":"i5"}]},
    {"when":{"tally":{"source":3,"state":"on"}},"do":{"command":"take","item":"i7"}},
    {"when":{"tally":{"source":3,"lamp":2,"state":"off"}},"do":{"command":"out","item":"i7"}}
  ]})");
  CHECK(c.problems.empty());
  REQUIRE(c.bindings.size() == 4);
  CHECK(c.bindings[0].kind == Binding::Kind::RossTalk); CHECK(c.bindings[0].match == "GPI 1");
  CHECK(c.bindings[1].kind == Binding::Kind::Osc); CHECK(c.bindings[1].actions.size() == 2);
  CHECK(c.bindings[2].kind == Binding::Kind::Tally); CHECK(c.bindings[2].source == 3); CHECK(c.bindings[2].lamp == 1); CHECK(c.bindings[2].on);
  CHECK(c.bindings[3].lamp == 2); CHECK_FALSE(c.bindings[3].on);
}

TEST_CASE("ligações: as ligações mal feitas saltam-se e as boas ficam") {
  const LinksConfig c = parseLinks(R"({"bindings":[
    {"when":{"osc":"sem barra"},"do":{"command":"take"}},
    {"when":{"rosstalk":"GPI zero"},"do":{"command":"take"}},
    {"when":{"tally":{"source":300,"state":"on"}},"do":{"command":"take"}},
    {"when":{"tally":{"source":1,"state":"talvez"}},"do":{"command":"take"}},
    {"when":{"osc":"/a","rosstalk":"GPI 1"},"do":{"command":"take"}},
    {"when":{"osc":"/b"}},
    {"when":{"osc":"/c"},"do":{"sem":"comando"}},
    {"when":{"osc":"/d"},"do":[]},
    {"when":{"osc":"/ok"},"do":{"command":"next"}},
    42
  ]})");
  CHECK(c.bindings.size() == 1);
  CHECK(c.bindings[0].match == "/ok");
  CHECK(c.problems.size() == 9);
}

TEST_CASE("ligações: há um máximo de ligações") {
  json list = json::array();
  for (std::size_t i = 0; i < kMaxBindings + 5; ++i) list.push_back({{"when", {{"osc", "/x" + std::to_string(i)}}}, {"do", {{"command", "next"}}}});
  const LinksConfig c = parseLinks(json({{"bindings", list}}).dump());
  CHECK(c.bindings.size() == kMaxBindings);
  CHECK_FALSE(c.problems.empty());
}

TEST_CASE("OSC embutido: os comandos do alinhamento sem configurar nada") {
  const LinksConfig c;
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/take"))) == std::vector<json>{{{"command", "take"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/out"))) == std::vector<json>{{{"command", "out"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/next"))) == std::vector<json>{{{"command", "next"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/previous"))) == std::vector<json>{{{"command", "previous"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/clear"))) == std::vector<json>{{{"command", "clear"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/take", {str("i4")}))) == std::vector<json>{{{"command", "take"}, {"item", "i4"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/out", {str("i4")}))) == std::vector<json>{{{"command", "out"}, {"item", "i4"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/key/F3"))) == std::vector<json>{{{"command", "key"}, {"key", "F3"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/key", {num(3)}))) == std::vector<json>{{{"command", "key"}, {"key", "F3"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/item/i4/toggle"))) == std::vector<json>{{{"command", "toggle"}, {"item", "i4"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/item/i4/update"))) == std::vector<json>{{{"command", "update"}, {"item", "i4"}}});
  CHECK(parsed(actionsForOsc(c, osc("/smartcg/item/i4/field/f1", {str("Novo texto")}))) ==
        std::vector<json>{{{"command", "edit"}, {"item", "i4"}, {"fields", {{"f1", "Novo texto"}}}}});
}

TEST_CASE("OSC embutido: o que não se conhece, ou vem mal formado, não faz nada") {
  const LinksConfig c;
  CHECK(actionsForOsc(c, osc("/outro/take")).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/voar")).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/key/F13")).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/key", {num(0)})).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/key", {num(13)})).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/item/Maiusculas/toggle")).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/item/i4/field/f1")).empty());              // sem o texto
  CHECK(actionsForOsc(c, osc("/smartcg/item/i4/field/f1", {num(5)})).size() == 1);  // o número vira texto
  CHECK(actionsForOsc(c, osc("/smartcg/item/i4/voar")).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/take/extra")).empty());
}

TEST_CASE("OSC: soltar um botão (0, falso) não dispara; carregar (1, verdadeiro, sem argumentos) dispara") {
  const LinksConfig c;
  CHECK(actionsForOsc(c, osc("/smartcg/take", {real(1.0f)})).size() == 1);
  CHECK(actionsForOsc(c, osc("/smartcg/take", {real(0.0f)})).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/take", {num(0)})).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/take", {flag(false)})).empty());
  CHECK(actionsForOsc(c, osc("/smartcg/take", {flag(true)})).size() == 1);
}

TEST_CASE("OSC: as ligações do operador somam-se às embutidas e valem para qualquer endereço") {
  const LinksConfig c = parseLinks(R"({"bindings":[
    {"when":{"osc":"/botao/5"},"do":{"command":"toggle","item":"i5"}},
    {"when":{"osc":"/smartcg/take"},"do":{"command":"clear"}}
  ]})");
  CHECK(parsed(actionsForOsc(c, osc("/botao/5"))) == std::vector<json>{{{"command", "toggle"}, {"item", "i5"}}});
  CHECK(actionsForOsc(c, osc("/botao/5", {real(0.0f)})).empty());
  const auto both = parsed(actionsForOsc(c, osc("/smartcg/take")));  // a ligação do operador e a embutida
  REQUIRE(both.size() == 2);
  CHECK(both[0]["command"] == "clear");
  CHECK(both[1]["command"] == "take");
}

TEST_CASE("RossTalk e tally: só as ligações do operador decidem") {
  const LinksConfig c = parseLinks(R"({"bindings":[
    {"when":{"rosstalk":"GPI 1"},"do":{"command":"take"}},
    {"when":{"rosstalk":"CC 1:2:3"},"do":{"command":"key","key":"F2"}},
    {"when":{"tally":{"source":3,"state":"on"}},"do":{"command":"take","item":"i7"}},
    {"when":{"tally":{"source":3,"state":"off"}},"do":{"command":"out","item":"i7"}}
  ]})");
  CHECK(parsed(actionsForRossTalk(c, "GPI 1")) == std::vector<json>{{{"command", "take"}}});
  CHECK(parsed(actionsForRossTalk(c, "CC 1:2:3")) == std::vector<json>{{{"command", "key"}, {"key", "F2"}}});
  CHECK(actionsForRossTalk(c, "GPI 2").empty());
  CHECK(parsed(actionsForTally(c, {3, 1, true})) == std::vector<json>{{{"command", "take"}, {"item", "i7"}}});
  CHECK(parsed(actionsForTally(c, {3, 1, false})) == std::vector<json>{{{"command", "out"}, {"item", "i7"}}});
  CHECK(actionsForTally(c, {3, 2, true}).empty());   // outro tally
  CHECK(actionsForTally(c, {4, 1, true}).empty());   // outra fonte
}
