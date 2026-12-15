#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <smartcg/outputs/null_output.h>

#include "engine_helpers.h"
#include "output_factory.h"

using namespace smartcg;
using json = nlohmann::json;

namespace {

// Uma saída de teste que se apresenta como placa SDI.
class PretendSdi : public NullOutput {
 public:
  explicit PretendSdi(const SdiSpec& spec) : NullOutput(kRate50), spec_(spec) {}
  OutputKind kind() const override { return OutputKind::Sdi; }
  int deviceIndex() const override { return spec_.device; }
  std::string format() const override { return spec_.format; }
  std::string name() const override { return "Falsa SDI (" + std::to_string(spec_.device) + ")"; }

 private:
  SdiSpec spec_;
};

SdiDevices oneCard() {
  SdiDevices devices;
  devices.availability = SdiAvailability::Ok;
  devices.devices.push_back({1, "Falsa SDI (1)", "Falsa SDI", 77, true, false, true, {"1080p50", "1080i50"}});
  return devices;
}

// Um controlador simulado com uma placa (número 1, identificador 77, só keyer externo, 1080p50 e 1080i50).
SdiBackend fakeBackend(std::vector<SdiSpec>* opened = nullptr) {
  SdiBackend backend;
  backend.list = [] { return oneCard(); };
  backend.open = [opened](GpuDevice&, const SdiSpec& spec, std::string& problem) -> std::unique_ptr<IOutput> {
    if (spec.device != 1) {
      problem = "a placa SDI " + std::to_string(spec.device) + " não existe";
      return nullptr;
    }
    if (opened) opened->push_back(spec);
    return std::make_unique<PretendSdi>(spec);
  };
  return backend;
}

EngineConfig::OutputSpec sdiOutput(int device, const char* format) {
  EngineConfig::OutputSpec spec;
  spec.sdi = true;
  spec.sdiSpec.device = device;
  spec.sdiSpec.format = format;
  return spec;
}

}  // namespace

TEST_CASE("as saídas SDI gravam-se e leem-se, com o identificador da placa") {
  TempWorkspace ws; const auto file = ws.path() / "definicoes.json";
  ws.write("definicoes.json", R"({"atalhos":{"F1":"take"}})");
  auto sdi = sdiOutput(1, "1080i50");
  sdi.sdiSpec.persistentId = 77; sdi.sdiSpec.keyer = KeyerMode::Internal; sdi.sdiSpec.straight = true; sdi.sdiSpec.queue = 5;
  EngineConfig::OutputSpec display; display.display = 2; display.content = OutputContent::Key;
  REQUIRE(saveOutputs(file, {display, sdi}));

  const json saved = json::parse(ws.read("definicoes.json"));
  CHECK(saved["atalhos"]["F1"] == "take");                              // o resto do ficheiro fica
  REQUIRE(saved["outputs"].size() == 2);
  CHECK(saved["outputs"][1] == json{{"sdi", 1}, {"id", 77}, {"format", "1080i50"}, {"keyer", "internal"}, {"alpha", "straight"}, {"queue", 5}});

  const auto read = readSavedOutputs(file);
  REQUIRE(read.size() == 2);
  CHECK_FALSE(read[0].sdi); CHECK(read[0].display == 2);
  CHECK(read[1].sdi); CHECK(read[1].sdiSpec.device == 1); CHECK(read[1].sdiSpec.persistentId == 77); CHECK(read[1].sdiSpec.format == "1080i50");
  CHECK(read[1].sdiSpec.keyer == KeyerMode::Internal); CHECK(read[1].sdiSpec.straight); CHECK(read[1].sdiSpec.queue == 5);
}

TEST_CASE("definições SDI estragadas são ignoradas sem deitar fora as boas") {
  TempWorkspace ws; const auto file = ws.path() / "definicoes.json";
  ws.write("definicoes.json", R"({"outputs":[{"sdi":1,"format":"8k"},{"sdi":"um","format":"1080i50"},{"sdi":1,"format":"1080p50","queue":99},{"sdi":0,"format":"1080p50"}]})");
  const auto read = readSavedOutputs(file);
  REQUIRE(read.size() == 1);
  CHECK(read[0].sdiSpec.format == "1080p50"); CHECK(read[0].sdiSpec.queue == 6);   // a fila fica dentro dos limites
}

TEST_CASE("validação de uma entrada SDI") {
  const SdiDevices devices = oneCard();
  SdiSpec spec;
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"format", "1080i50"}}, devices, spec) == "");
  CHECK(spec.device == 1); CHECK(spec.persistentId == 77); CHECK(spec.format == "1080i50");
  CHECK(spec.keyer == KeyerMode::External); CHECK_FALSE(spec.straight); CHECK(spec.queue == 3);

  CHECK(parseSdiEntry(json{{"sdi", 1}, {"format", "1080p50"}, {"keyer", "external"}, {"alpha", "straight"}, {"queue", 2}}, devices, spec) == "");
  CHECK(spec.straight); CHECK(spec.queue == 2);

  auto why = [&](const json& entry) { SdiSpec ignored; return parseSdiEntry(entry, devices, ignored); };
  CHECK(why({{"sdi", 1}}).find("format") != std::string::npos);
  CHECK(why({{"sdi", 1}, {"format", "4k"}}) == "o formato \"4k\" não existe");
  CHECK(why({{"sdi", 1}, {"format", "720p50"}}) == "a placa SDI 1 não faz 720p50 com keyer");
  CHECK(why({{"sdi", 9}, {"format", "1080i50"}}) == "a placa SDI 9 não existe");
  CHECK(why({{"sdi", "um"}, {"format", "1080i50"}}).find("\"sdi\"") != std::string::npos);
  CHECK(why({{"sdi", 1}, {"format", "1080i50"}, {"keyer", "ambos"}}) == "\"keyer\" tem de ser external ou internal");
  CHECK(why({{"sdi", 1}, {"format", "1080i50"}, {"keyer", "internal"}}) == "a placa SDI 1 não tem keyer interno");
  CHECK(why({{"sdi", 1}, {"format", "1080i50"}, {"alpha", "meio"}}) == "\"alpha\" tem de ser premultiplied ou straight");
  CHECK(why({{"sdi", 1}, {"format", "1080i50"}, {"queue", 1}}) == "\"queue\" tem de estar entre 2 e 6");
  CHECK(why({{"sdi", 1}, {"format", "1080i50"}, {"queue", 7}}) == "\"queue\" tem de estar entre 2 e 6");
  CHECK(why({{"sdi", 1}, {"format", "1080i50"}, {"queue", "três"}}) == "\"queue\" tem de estar entre 2 e 6");
}

TEST_CASE("o identificador da placa ganha ao número, e sem controlador ou sem suporte diz-se porquê") {
  SdiDevices two = oneCard();
  two.devices.push_back({2, "Falsa SDI (2)", "Falsa SDI", 88, true, true, true, {"1080i50"}});
  SdiSpec spec;
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"id", 88}, {"format", "1080i50"}}, two, spec) == "");
  CHECK(spec.device == 2); CHECK(spec.persistentId == 88);
  // Um identificador que já não existe não cai noutra placa com o mesmo número: os grafismos iam sair por outro lado.
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"id", 999}, {"format", "1080i50"}}, two, spec) == "a placa SDI escolhida já não está ligada");
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"id", 0}, {"format", "1080i50"}}, two, spec) == "");      // sem identificador vale o número
  CHECK(spec.device == 1); CHECK(spec.persistentId == 77);

  SdiDevices none; none.availability = SdiAvailability::DriverMissing;
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"format", "1080i50"}}, none, spec) == "o controlador Desktop Video da Blackmagic não está instalado");
  none.availability = SdiAvailability::NotBuilt;
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"format", "1080i50"}}, none, spec) == "esta compilação não inclui suporte DeckLink");
}

TEST_CASE("uma saída SDI gravada cuja placa já não existe fica de fora, com o motivo, e as outras abrem") {
  auto gpu = GpuDevice::create(true);
  std::vector<SdiSpec> opened;
  EngineConfig::OutputSpec clock; clock.null = true; clock.nullFps = 50;
  BuiltOutputs built = buildOutputs(gpu, {sdiOutput(5, "1080i50"), clock, sdiOutput(1, "1080p50")}, fakeBackend(&opened));
  REQUIRE(built.outputs.size() == 2);
  REQUIRE(built.problems.size() == 1); CHECK(built.problems[0].find("placa SDI 5") != std::string::npos);
  CHECK(built.outputs[0]->kind() == OutputKind::Clock); CHECK(built.outputs[1]->kind() == OutputKind::Sdi);
  REQUIRE(opened.size() == 1); CHECK(opened[0].format == "1080p50");
}

TEST_CASE("a descrição das placas para a API") {
  const json j = json::parse(sdiDevicesJson(oneCard()));
  CHECK(j["available"] == true); CHECK(j["reason"] == "");
  REQUIRE(j["devices"].size() == 1);
  CHECK(j["devices"][0] == json{{"index", 1}, {"name", "Falsa SDI (1)"}, {"model", "Falsa SDI"}, {"id", 77},
                                {"keyer", {{"external", true}, {"internal", false}}}, {"reference", true}, {"formats", {"1080p50", "1080i50"}}});
  SdiDevices none; none.availability = SdiAvailability::DriverMissing;
  CHECK(json::parse(sdiDevicesJson(none)) == json{{"available", false}, {"reason", "driver-missing"}, {"devices", json::array()}});
  none.availability = SdiAvailability::NotBuilt;
  CHECK(json::parse(sdiDevicesJson(none))["reason"] == "not-built");
}

TEST_CASE("a norma de cor e a gama só se gravam quando não são as de omissão, e leem-se de volta") {
  TempWorkspace ws; const auto file = ws.path() / "definicoes.json";
  auto sdi = sdiOutput(1, "1080p50");
  sdi.sdiSpec.color = {ColorSpace::Pq, SignalRange::Legal};
  EngineConfig::OutputSpec display; display.display = 2; display.color = {ColorSpace::Hlg, SignalRange::Full};
  EngineConfig::OutputSpec plain; plain.display = 3;
  REQUIRE(saveOutputs(file, {display, sdi, plain}));
  const json saved = json::parse(ws.read("definicoes.json"));
  CHECK(saved["outputs"][0] == json{{"display", 2}, {"content", "fill"}, {"color", "hlg"}});
  CHECK(saved["outputs"][1]["color"] == "pq"); CHECK(saved["outputs"][1]["range"] == "legal");
  CHECK(saved["outputs"][2] == json{{"display", 3}, {"content", "fill"}});     // sem cor nem gama: igual ao que sempre foi

  const auto read = readSavedOutputs(file);
  REQUIRE(read.size() == 3);
  CHECK(read[0].color == OutputColor{ColorSpace::Hlg, SignalRange::Full});
  CHECK(read[1].sdiSpec.color == OutputColor{ColorSpace::Pq, SignalRange::Legal});
  CHECK(read[2].color == OutputColor{});
}

TEST_CASE("uma cor ilegível nas definições não perde a saída") {
  TempWorkspace ws; const auto file = ws.path() / "definicoes.json";
  ws.write("definicoes.json", R"({"outputs":[{"display":1,"content":"fill","color":"dolby"},{"sdi":1,"format":"1080p50","range":"larga"}]})");
  const auto read = readSavedOutputs(file);
  REQUIRE(read.size() == 2);
  CHECK(read[0].color == OutputColor{}); CHECK(read[1].sdiSpec.color == OutputColor{});
}

TEST_CASE("validação da norma de cor e da gama de uma saída") {
  OutputColor color;
  CHECK(parseColorFields(json{{"color", "rec2020"}, {"range", "legal"}}, color) == "");
  CHECK(color == OutputColor{ColorSpace::Rec2020, SignalRange::Legal});
  CHECK(parseColorFields(json::object(), color) == "");     // sem nada, fica como está
  CHECK(color == OutputColor{ColorSpace::Rec2020, SignalRange::Legal});
  CHECK(parseColorFields(json{{"color", "dolby"}}, color) == "\"color\" tem de ser rec709, rec2020, hlg ou pq");
  CHECK(parseColorFields(json{{"color", 7}}, color) == "\"color\" tem de ser rec709, rec2020, hlg ou pq");
  CHECK(parseColorFields(json{{"range", "larga"}}, color) == "\"range\" tem de ser full ou legal");

  const SdiDevices devices = oneCard();
  SdiSpec spec;
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"format", "1080p50"}, {"color", "hlg"}, {"range", "legal"}}, devices, spec) == "");
  CHECK(spec.color == OutputColor{ColorSpace::Hlg, SignalRange::Legal});
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"format", "1080p50"}}, devices, spec) == "");
  CHECK(spec.color == OutputColor{});                     // cada entrada começa pelas omissões
  CHECK(parseSdiEntry(json{{"sdi", 1}, {"format", "1080p50"}, {"color", "dolby"}}, devices, spec) == "\"color\" tem de ser rec709, rec2020, hlg ou pq");
}
