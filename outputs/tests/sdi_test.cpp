#include <doctest/doctest.h>
#include <smartcg/outputs/null_output.h>
#include <smartcg/outputs/sdi.h>

using namespace smartcg;

TEST_CASE("sem controlador ou sem SDK, a lista de placas diz porquê e abrir falha com motivo") {
  const SdiDevices found = listSdiDevices();
#ifdef SMARTCG_HAVE_DECKLINK
  CHECK(found.availability != SdiAvailability::NotBuilt);
#else
  CHECK(found.availability == SdiAvailability::NotBuilt);
#endif
  if (found.availability != SdiAvailability::Ok) CHECK(found.devices.empty());

  auto gpu = GpuDevice::create(true);
  std::string problem;
  SdiSpec spec;
  spec.device = 99;
  CHECK(openSdiOutput(gpu, spec, problem) == nullptr);
  CHECK(!problem.empty());
}

TEST_CASE("os valores por omissão de uma saída SDI") {
  const SdiSpec spec;
  CHECK(spec.device == 1); CHECK(spec.format == "1080i50"); CHECK(spec.keyer == KeyerMode::External);
  CHECK_FALSE(spec.straight); CHECK(spec.queue == 3);
  CHECK(kMinSdiQueue == 2); CHECK(kMaxSdiQueue == 6);
}

TEST_CASE("o tipo de saída decide quem marca o ritmo: SDI, depois ecrã, depois relógio") {
  NullOutput clock(kRate50);
  CHECK(clock.kind() == OutputKind::Clock); CHECK(clock.clockPriority() == 0);
  CHECK(clock.format().empty()); CHECK(clock.deviceIndex() == 0);
  CHECK(clock.stats().late == 0); CHECK(clock.stats().reference == Reference::NotApplicable);

  struct Pretend : NullOutput {
    OutputKind what;
    Pretend(OutputKind k) : NullOutput(kRate50), what(k) {}
    OutputKind kind() const override { return what; }
  };
  CHECK(Pretend(OutputKind::Display).clockPriority() == 1);
  CHECK(Pretend(OutputKind::Sdi).clockPriority() == 2);
}
