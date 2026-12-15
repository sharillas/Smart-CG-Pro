#include <doctest/doctest.h>
#include <nlohmann/json.hpp>
#include <smartcg/outputs/null_output.h>

#include <atomic>
#include <string>

#include "engine_helpers.h"
#include "frame_loop.h"
#include "input_service.h"
#include "output_factory.h"

using namespace smartcg;
using json = nlohmann::json;

namespace {

class StubInput final : public ISdiInput {
 public:
  explicit StubInput(std::string name) : name_(std::move(name)) {}
  std::string name() const override { return name_; }
  SdiInputStatus status() const override { return {false, "", 0}; }
  bool copyLatest(SdiInputFrame&, std::uint64_t) override { return false; }

 private:
  std::string name_;
};

struct Fixture {
  TempWorkspace ws;
  GpuDevice gpu = GpuDevice::create(true);
  FrameLoop loop{gpu, 1920, 1080};
  std::filesystem::path settings = ws.path() / "definicoes.json";
  SdiAvailability availability = SdiAvailability::Ok;
  std::string failWith;  // se não for vazio, abrir falha com isto
  std::vector<SdiInputSpec> opened;

  Fixture() {
    loop.setOutputs([] { std::vector<std::unique_ptr<IOutput>> v; v.push_back(std::make_unique<NullOutput>(kRate50)); return v; }());
    loop.start();
  }
  InputBackend backend() {
    InputBackend b;
    b.list = [this] {
      SdiInputs inputs;
      inputs.availability = availability;
      if (availability == SdiAvailability::Ok) inputs.devices = {{1, "DeckLink Duo 2 (1)", "DeckLink Duo 2", 111}, {2, "DeckLink Duo 2 (3)", "DeckLink Duo 2", 222}};
      return inputs;
    };
    b.open = [this](const SdiInputSpec& spec, std::string& problem) -> std::unique_ptr<ISdiInput> {
      opened.push_back(spec);
      if (!failWith.empty()) { problem = failWith; return nullptr; }
      return std::make_unique<StubInput>("entrada " + std::to_string(spec.device));
    };
    return b;
  }
  std::string saved() const { return ws.read("definicoes.json"); }
};

}  // namespace

TEST_CASE("entrada: pedir uma placa abre-a, grava-a e volta a abri-la no arranque") {
  Fixture f;
  InputService service(f.loop, f.settings, f.backend());
  service.start();
  CHECK_FALSE(f.loop.inputInfo().open);
  json status = json::parse(service.json());
  CHECK(status["open"] == false);
  CHECK(status["requested"].is_null());
  CHECK(status["availability"] == "ok");
  CHECK(status["devices"].size() == 2);
  CHECK(status["devices"][1]["id"] == 222);

  const auto result = service.apply(R"({"input":{"device":2}})");
  REQUIRE(result.status == 200);
  CHECK(f.loop.inputInfo().open);
  CHECK(f.loop.inputInfo().name == "entrada 2");
  REQUIRE(f.opened.size() == 1);
  CHECK(f.opened[0].persistentId == 222);   // o identificador da placa encontrada, não só o número
  status = json::parse(service.json());
  CHECK(status["requested"]["device"] == 2);
  CHECK(status["requested"]["id"] == 222);
  CHECK(json::parse(f.saved())["input"]["id"] == 222);

  // Um motor novo com a mesma pasta: abre a mesma entrada sem ninguém pedir.
  f.loop.setInput(nullptr);
  InputService again(f.loop, f.settings, f.backend());
  again.start();
  CHECK(f.loop.inputInfo().open);
  CHECK(f.loop.inputInfo().name == "entrada 2");
  f.loop.stop();
}

TEST_CASE("entrada: o que não se pode abrir deixa tudo como estava e diz porquê") {
  Fixture f;
  InputService service(f.loop, f.settings, f.backend());
  REQUIRE(service.apply(R"({"input":{"device":1}})").status == 200);
  const std::string before = f.saved();

  CHECK(service.apply(R"({"input":{"device":7}})").status == 422);
  auto missing = service.apply(R"({"input":{"device":1,"id":999}})");
  CHECK(missing.status == 422);
  CHECK(missing.error.find("já não está ligada") != std::string::npos);   // com identificador não cai noutra placa
  f.failWith = "este conector está ocupado";
  auto busy = service.apply(R"({"input":{"device":2}})");
  CHECK(busy.status == 422);
  CHECK(busy.error == "este conector está ocupado");
  CHECK(f.loop.inputInfo().name == "entrada 1");   // a que estava aberta continua
  CHECK(f.saved() == before);

  CHECK(service.apply("lixo").status == 400);
  CHECK(service.apply(R"({"nada":1})").status == 400);
  CHECK(service.apply(R"({"input":{"device":"um"}})").status == 400);
  CHECK(service.apply(R"({"input":{}})").status == 400);
  CHECK(service.apply(R"({"input":{"device":1,"id":"x"}})").status == 400);

  f.availability = SdiAvailability::DriverMissing;
  CHECK(service.apply(R"({"input":{"device":1}})").error.find("Desktop Video") != std::string::npos);
  f.availability = SdiAvailability::NotBuilt;
  CHECK(service.apply(R"({"input":{"device":1}})").error.find("DeckLink") != std::string::npos);
  CHECK(json::parse(service.json())["availability"] == "not-built");
  f.loop.stop();
}

TEST_CASE("entrada: null fecha e esquece; uma gravada que já não abre fica por abrir, com o motivo") {
  Fixture f;
  InputService service(f.loop, f.settings, f.backend());
  REQUIRE(service.apply(R"({"input":{"device":1}})").status == 200);
  REQUIRE(service.apply(R"({"input":null})").status == 200);
  CHECK_FALSE(f.loop.inputInfo().open);
  CHECK_FALSE(json::parse(f.saved()).contains("input"));
  CHECK(json::parse(service.json())["requested"].is_null());

  REQUIRE(service.apply(R"({"input":{"device":2}})").status == 200);
  f.loop.setInput(nullptr);
  f.failWith = "a placa foi retirada";
  InputService reopened(f.loop, f.settings, f.backend());
  reopened.start();
  CHECK_FALSE(f.loop.inputInfo().open);
  const json status = json::parse(reopened.json());
  CHECK(status["problem"] == "a placa foi retirada");
  CHECK(status["requested"]["device"] == 2);   // continua pedida: quem olhar pode tentar outra vez
  f.loop.stop();
}
