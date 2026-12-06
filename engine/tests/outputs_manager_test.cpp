#include <doctest/doctest.h>
#include <smartcg/outputs/null_output.h>

#include <mutex>

#include "engine_helpers.h"
#include "outputs_manager.h"

using namespace smartcg;

namespace {

// O que aconteceu às placas, pela ordem: "abrir 1 1080i50", "fechar 1 1080i50".
struct CardLog {
  std::mutex mutex;
  std::vector<std::string> events;
  void add(const std::string& event) {
    const std::lock_guard lock(mutex);
    events.push_back(event);
  }
  std::vector<std::string> take() {
    const std::lock_guard lock(mutex);
    std::vector<std::string> out;
    out.swap(events);
    return out;
  }
};

class PretendSdi : public NullOutput {
 public:
  PretendSdi(const SdiSpec& spec, CardLog& log) : NullOutput(kRate50), spec_(spec), log_(log) { log_.add("abrir " + label()); }
  ~PretendSdi() override { log_.add("fechar " + label()); }
  OutputKind kind() const override { return OutputKind::Sdi; }
  int deviceIndex() const override { return spec_.device; }
  std::string format() const override { return spec_.format; }
  std::string name() const override { return "Falsa SDI " + label(); }

 private:
  std::string label() const { return std::to_string(spec_.device) + " " + spec_.format; }
  SdiSpec spec_;
  CardLog& log_;
};

// Um controlador simulado: abre qualquer placa, menos no formato "1080p60", que falha como se a placa não o fizesse.
// Uma placa aberta duas vezes ao mesmo tempo falha, como numa placa verdadeira.
struct Backend {
  CardLog log;
  std::mutex mutex;
  std::vector<int> open;  // placas abertas neste momento
  NullOutput* last = nullptr;  // a última saída aberta, para o teste a poder perder

  SdiBackend backend() {
    SdiBackend b;
    b.list = [] { return SdiDevices{}; };
    b.open = [this](GpuDevice&, const SdiSpec& spec, std::string& problem) -> std::unique_ptr<IOutput> {
      if (spec.format == "1080p60") {
        problem = "placa SDI " + std::to_string(spec.device) + ": o formato 1080p60 não é suportado com keyer nesta placa";
        return nullptr;
      }
      {
        const std::lock_guard lock(mutex);
        for (int device : open)
          if (device == spec.device) {
            problem = "placa SDI " + std::to_string(spec.device) + ": a placa pode estar a ser usada por outro programa";
            return nullptr;
          }
        open.push_back(spec.device);
      }
      struct Releasing : PretendSdi {
        Releasing(const SdiSpec& s, CardLog& l, Backend& b) : PretendSdi(s, l), backend(b), device(s.device) {}
        ~Releasing() override {
          const std::lock_guard lock(backend.mutex);
          std::erase(backend.open, device);
        }
        Backend& backend;
        int device;
      };
      auto output = std::make_unique<Releasing>(spec, log, *this);
      last = output.get();
      return output;
    };
    return b;
  }
};

EngineConfig::OutputSpec sdi(int device, const char* format, std::int64_t id = 0, int queue = 3) {
  EngineConfig::OutputSpec spec;
  spec.sdi = true;
  spec.sdiSpec.device = device;
  spec.sdiSpec.format = format;
  spec.sdiSpec.persistentId = id;
  spec.sdiSpec.queue = queue;
  return spec;
}

EngineConfig::OutputSpec clock(double fps) {
  EngineConfig::OutputSpec spec;
  spec.null = true;
  spec.nullFps = fps;
  return spec;
}

struct Rig {
  GpuDevice gpu = GpuDevice::create(true);
  FrameLoop loop{gpu, 1920, 1080};
  Backend cards;
  OutputsManager outputs{gpu, loop, cards.backend()};
  Rig() { loop.start(); }
  ~Rig() { loop.stop(); }
  std::vector<std::string> formats() {
    std::vector<std::string> out;
    for (const OutputInfo& info : loop.status().outputs)
      if (info.kind == "sdi") out.push_back(std::to_string(info.device) + " " + info.format);
    return out;
  }
};

using Events = std::vector<std::string>;

}  // namespace

TEST_CASE("voltar a aplicar as mesmas saídas não fecha nem reabre a placa") {
  Rig rig;
  CHECK(rig.outputs.apply({sdi(1, "1080i50")}).status == 200);
  CHECK(rig.cards.log.take() == Events{"abrir 1 1080i50"});
  CHECK(rig.outputs.apply({sdi(1, "1080i50")}).status == 200);
  CHECK(rig.outputs.apply({sdi(1, "1080i50"), clock(25)}).status == 200);   // juntar outra saída também não lhe toca
  CHECK(rig.cards.log.take().empty());
  CHECK(rig.formats() == Events{"1 1080i50"});
  CHECK(rig.loop.status().outputs.size() == 2);
  REQUIRE(rig.outputs.applied().size() == 2);
}

TEST_CASE("mudar o pedido de uma placa fecha a saída antiga antes de abrir a nova, e só essa") {
  Rig rig;
  REQUIRE(rig.outputs.apply({sdi(1, "1080i50"), sdi(2, "1080p50")}).status == 200);
  rig.cards.log.take();
  CHECK(rig.outputs.apply({sdi(1, "1080p50"), sdi(2, "1080p50")}).status == 200);
  CHECK(rig.cards.log.take() == Events{"fechar 1 1080i50", "abrir 1 1080p50"});     // a placa 2 nem deu por isso
  CHECK(rig.formats().size() == 2);
  CHECK(rig.outputs.apply({sdi(1, "1080p50", 0, /*fila*/ 5), sdi(2, "1080p50")}).status == 200);   // a fila também é pedido
  CHECK(rig.cards.log.take() == Events{"fechar 1 1080p50", "abrir 1 1080p50"});
}

TEST_CASE("se a nova saída não abrir, a anterior volta e o pedido é recusado com o motivo") {
  Rig rig;
  REQUIRE(rig.outputs.apply({sdi(1, "1080i50"), clock(50)}).status == 200);
  rig.cards.log.take();
  const OutputsManager::Result r = rig.outputs.apply({sdi(1, "1080p60")});
  CHECK(r.status == 500); CHECK(r.error.find("1080p60") != std::string::npos);
  CHECK(rig.cards.log.take() == Events{"fechar 1 1080i50", "abrir 1 1080i50"});     // fechou para tentar, e repôs
  CHECK(rig.formats() == Events{"1 1080i50"});
  CHECK(rig.loop.status().outputs.size() == 2);                         // o relógio pedido antes também ficou
  REQUIRE(rig.outputs.applied().size() == 2);
  CHECK(rig.outputs.applied()[0].sdiSpec.format == "1080i50");          // o que está pedido é o que estava
  CHECK(rig.outputs.apply({sdi(1, "1080i50"), clock(50)}).status == 200);
  CHECK(rig.cards.log.take().empty());                                  // e continua a ser reconhecido como o mesmo
}

TEST_CASE("uma saída nova que não abre não mexe nas que estão a correr") {
  Rig rig;
  REQUIRE(rig.outputs.apply({sdi(1, "1080i50")}).status == 200);
  rig.cards.log.take();
  CHECK(rig.outputs.apply({sdi(1, "1080i50"), sdi(2, "1080p60")}).status == 500);
  CHECK(rig.cards.log.take().empty());
  CHECK(rig.formats() == Events{"1 1080i50"});
}

TEST_CASE("a mesma placa conhecida por outro número conta como a mesma, pelo identificador") {
  Rig rig;
  // Gravada como placa 1; o controlador passou a mostrá-la como 2. O arranque abriu-a pelo identificador.
  CHECK(rig.outputs.startWith({sdi(1, "1080i50", /*id*/ 77)}).empty());
  rig.cards.log.take();
  CHECK(rig.outputs.apply({sdi(2, "1080i50", 77)}).status == 200);      // o pedido chega com o número de agora
  CHECK(rig.cards.log.take().empty());
}

TEST_CASE("tirar a placa do pedido fecha-a; uma lista vazia fecha tudo") {
  Rig rig;
  REQUIRE(rig.outputs.apply({sdi(1, "1080i50"), sdi(2, "1080i50")}).status == 200);
  rig.cards.log.take();
  CHECK(rig.outputs.apply({sdi(2, "1080i50")}).status == 200);
  CHECK(rig.cards.log.take() == Events{"fechar 1 1080i50"});
  CHECK(rig.outputs.apply({}).status == 200);
  CHECK(rig.cards.log.take() == Events{"fechar 2 1080i50"});
  CHECK(rig.loop.status().outputs.at(0).kind == "clock");
  CHECK(rig.outputs.applied().empty());
}

TEST_CASE("no arranque, o que não abre fica dito no estado e continua pedido, para se poder tentar outra vez") {
  Rig rig;
  const std::vector<std::string> problems = rig.outputs.startWith({sdi(1, "1080p60"), sdi(2, "1080i50")});
  REQUIRE(problems.size() == 1); CHECK(problems[0].find("1080p60") != std::string::npos);
  CHECK(rig.formats() == Events{"2 1080i50"});
  CHECK(rig.loop.status().outputProblems == problems);
  REQUIRE(rig.outputs.applied().size() == 2);                           // o Studio vê o que estava pedido
  // Aplicar com sucesso limpa os problemas.
  CHECK(rig.outputs.apply({sdi(2, "1080i50")}).status == 200);
  CHECK(rig.loop.status().outputProblems.empty());
}

TEST_CASE("uma saída perdida é reaberta quando se volta a aplicar o mesmo pedido") {
  Rig rig;
  REQUIRE(rig.outputs.apply({sdi(1, "1080i50")}).status == 200);
  rig.cards.log.take();
  REQUIRE(rig.cards.last != nullptr);
  rig.cards.last->failNextPresent();
  REQUIRE(waitUntil([&] { return rig.loop.status().outputs.at(0).status == "perdida"; }, 2.0));
  CHECK(rig.outputs.apply({sdi(1, "1080i50")}).status == 200);
  CHECK(rig.cards.log.take() == Events{"fechar 1 1080i50", "abrir 1 1080i50"});
  CHECK(rig.loop.status().outputs.at(0).status == "ok");
}
