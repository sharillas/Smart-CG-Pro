#include <doctest/doctest.h>
#include <smartcg/core/scene.h>
#include <smartcg/render/compositor.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <thread>

#include "alloc_counter.h"
#include "decklink/decklink_output.h"
#include "fake_decklink.h"

using namespace smartcg;
using namespace smartcg::testing;
using namespace std::chrono_literals;

namespace doctest {
template <>
struct StringMaker<std::array<int, 4>> {
  static String convert(const std::array<int, 4>& v) {
    return (std::to_string(v[0]) + "," + std::to_string(v[1]) + "," + std::to_string(v[2]) + "," + std::to_string(v[3])).c_str();
  }
};
}  // namespace doctest

namespace {

SdiSpec spec(const char* format, KeyerMode keyer = KeyerMode::External, bool straight = false, int queue = 3) {
  SdiSpec s;
  s.format = format;
  s.keyer = keyer;
  s.straight = straight;
  s.queue = queue;
  return s;
}

std::unique_ptr<DeckLinkOutput> make(GpuDevice& gpu, FakeDeckLink& fake, const SdiSpec& s) {
  const VideoFormat* format = findVideoFormat(s.format);
  REQUIRE(format != nullptr);
  return std::make_unique<DeckLinkOutput>(gpu, Microsoft::WRL::ComPtr<IDeckLink>(&fake), 1, s, *format);
}

// A saída já aberta.
std::unique_ptr<DeckLinkOutput> open(GpuDevice& gpu, FakeDeckLink& fake, const SdiSpec& s) {
  auto out = make(gpu, fake, s);
  const bool started = out->start();
  if (!started) FAIL("a saída não abriu: " << out->problem());
  return out;
}

// Uma composição 1920×1080 de cor uniforme. `color` é a cor por multiplicar; `opacity` o alfa.
struct Solid {
  Compositor compositor;
  Solid(GpuDevice& gpu, const char* color, float opacity) : compositor(gpu, 1920, 1080) {
    compositor.begin();
    compositor.drawRect({0, 0, 1920, 1080, opacity}, parseColor(color), 0);
    compositor.end();
  }
  ID3D11ShaderResourceView* srv() { return compositor.result(); }
};

std::array<int, 4> pixel(const std::vector<std::uint8_t>& bgra, int width, int x, int y) {
  const auto i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4;
  return {bgra[i], bgra[i + 1], bgra[i + 2], bgra[i + 3]};
}

bool closeTo(const std::array<int, 4>& a, const std::array<int, 4>& b) {
  for (std::size_t i = 0; i < 4; i++)
    if (std::abs(a[i] - b[i]) > 1) return false;
  return true;
}

bool contains(const std::vector<std::string>& calls, const std::string& what) { return std::find(calls.begin(), calls.end(), what) != calls.end(); }

bool anyStartsWith(const std::vector<std::string>& calls, const std::string& prefix) {
  return std::any_of(calls.begin(), calls.end(), [&](const std::string& c) { return c.rfind(prefix, 0) == 0; });
}

std::vector<std::string> tail(const std::vector<std::string>& calls, std::size_t count) {
  return {calls.end() - static_cast<std::ptrdiff_t>(std::min(count, calls.size())), calls.end()};
}

}  // namespace

TEST_CASE("abrir segue a ordem certa e deixa a fila inicial agendada") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  auto out = open(gpu, f, spec("1080p50"));
  CHECK(f.calls == std::vector<std::string>{"DoesSupportVideoMode Hp50 BGRA keying", "EnableVideoOutput Hp50", "Keyer.Enable external",
                                            "Keyer.SetLevel 255", "SetCallback set", "ScheduleVideoFrame 0", "ScheduleVideoFrame 1",
                                            "ScheduleVideoFrame 2", "StartScheduledPlayback"});
  CHECK(out->kind() == OutputKind::Sdi); CHECK(out->format() == "1080p50"); CHECK(out->clockPriority() == 2); CHECK(out->deviceIndex() == 1);
  CHECK(out->name() == "DeckLink Duo 2 (1) · 1080p50 · key externo");
  CHECK(out->content() == OutputContent::FillKey); CHECK(out->rate().num == 50); CHECK_FALSE(out->lost());
  REQUIRE(f.scheduled.size() == 3);
  CHECK(f.scheduled[0].pixels == std::vector<std::uint8_t>(1920u * 1080 * 4, 0));     // a fila inicial é transparente
  CHECK(f.scheduled[2].time == 2000); CHECK(f.scheduled[2].duration == 1000); CHECK(f.scheduled[2].scale == 50000);
}

TEST_CASE("a fila pedida decide quantos frames ficam à frente") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  auto out = open(gpu, f, spec("1080p50", KeyerMode::External, false, 5));
  CHECK(f.scheduled.size() == 5);
}

TEST_CASE("formato sem keyer nesta placa: não abre, diz porquê e não liga nada") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  auto out = make(gpu, f, spec("1080p60"));
  CHECK_FALSE(out->start()); CHECK(out->problem().find("1080p60") != std::string::npos);
  CHECK_FALSE(anyStartsWith(f.calls, "EnableVideoOutput")); CHECK_FALSE(f.videoEnabled);
  CHECK_FALSE(out->present(nullptr, false));                                           // sem abrir, não faz nada
}

TEST_CASE("placa ocupada por outro programa: não abre e diz porquê") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; f.options.enableVideoOutputResult = E_ACCESSDENIED;
  auto out = make(gpu, f, spec("1080p50"));
  CHECK_FALSE(out->start()); CHECK(out->problem().find("outro programa") != std::string::npos);
  CHECK_FALSE(anyStartsWith(f.calls, "Keyer.Enable")); CHECK(f.scheduled.empty());
}

TEST_CASE("se o keyer não ligar, a saída de vídeo é desligada outra vez") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; f.options.keyerEnableResult = E_FAIL;
  auto out = make(gpu, f, spec("1080p50"));
  CHECK_FALSE(out->start()); CHECK(out->problem().find("keyer") != std::string::npos);
  CHECK(f.calls.back() == "DisableVideoOutput"); CHECK_FALSE(f.videoEnabled);
}

TEST_CASE("perfil sem keyer: ativa primeiro o perfil que o tem; sem nenhum, não abre") {
  auto gpu = GpuDevice::create(true);
  FakeDeckLink f; f.options.keyerNeedsProfile = true;
  auto out = open(gpu, f, spec("1080p50"));
  CHECK(f.calls.front() == "Profile.SetActive keyer"); CHECK(f.activeProfileHasKeyer()); CHECK(f.keyerEnabled);

  FakeDeckLink g; g.options.externalKey = false;
  auto none = make(gpu, g, spec("1080p50"));
  CHECK_FALSE(none->start()); CHECK(none->problem().find("keyer externo") != std::string::npos);
  CHECK_FALSE(anyStartsWith(g.calls, "EnableVideoOutput"));
}

TEST_CASE("keyer interno: Enable(FALSE) e sempre premultiplied") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  auto out = open(gpu, f, spec("1080p50", KeyerMode::Internal, /*straight*/ true));
  CHECK(contains(f.calls, "Keyer.Enable internal")); CHECK_FALSE(contains(f.calls, "Keyer.Enable external"));
  CHECK(out->content() == OutputContent::FillKey);
  CHECK(out->name() == "DeckLink Duo 2 (1) · 1080p50 · key interno");
}

TEST_CASE("cada frame leva a cor e o alfa da composição e é agendado no instante seguinte") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid half(gpu, "#FF0000", 0.5f);
  auto out = open(gpu, f, spec("1080p50"));
  f.complete(bmdOutputFrameCompleted);                                                 // abre um lugar na fila
  REQUIRE(out->present(half.srv(), true));
  REQUIRE(f.scheduled.size() == 3);
  const auto& s = f.scheduled.back();
  CHECK(s.time == 3 * s.duration); CHECK(s.duration == 1000); CHECK(s.scale == 50000);
  CHECK(closeTo(pixel(s.pixels, 1920, 100, 100), {0, 0, 128, 128}));                      // B, G, R, A: premultiplied
  CHECK(closeTo(pixel(s.pixels, 1920, 1919, 1079), {0, 0, 128, 128}));
}

TEST_CASE("straight: a cor vai por multiplicar, o alfa é o mesmo") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid half(gpu, "#FF0000", 0.5f);
  auto out = open(gpu, f, spec("1080p50", KeyerMode::External, /*straight*/ true));
  CHECK(out->content() == OutputContent::FillKeyStraight);
  f.complete(bmdOutputFrameCompleted);
  REQUIRE(out->present(half.srv(), true));
  CHECK(closeTo(pixel(f.scheduled.back().pixels, 1920, 100, 100), {0, 0, 255, 128}));
}

TEST_CASE("entrelaçado: dois passos fazem um frame, linhas pares do primeiro e ímpares do segundo") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid red(gpu, "#FF0000", 1.0f), green(gpu, "#00FF00", 1.0f);
  auto out = open(gpu, f, spec("1080i50"));
  CHECK(out->rate().num == 50);                                                        // o motor dá um passo por campo
  CHECK(f.scheduled[1].duration == 1000); CHECK(f.scheduled[1].scale == 25000);        // a placa recebe 25 frames
  f.complete(bmdOutputFrameCompleted);
  const auto before = f.scheduled.size();
  REQUIRE(out->present(red.srv(), true));   CHECK(f.scheduled.size() == before);       // primeiro campo: ainda nada
  REQUIRE(out->present(green.srv(), true)); REQUIRE(f.scheduled.size() == before + 1);
  const auto& s = f.scheduled.back();
  CHECK(s.time == 3 * 1000);
  CHECK(pixel(s.pixels, 1920, 5, 0) == std::array<int, 4>{0, 0, 255, 255});            // linha 0: do primeiro passo
  CHECK(pixel(s.pixels, 1920, 5, 1) == std::array<int, 4>{0, 255, 0, 255});            // linha 1: do segundo
  CHECK(pixel(s.pixels, 1920, 5, 1078) == std::array<int, 4>{0, 0, 255, 255});
  CHECK(pixel(s.pixels, 1920, 5, 1079) == std::array<int, 4>{0, 255, 0, 255});
}

TEST_CASE("entrelaçado sem marcar o ritmo e com a fila cheia: perde o frame inteiro e recomeça no primeiro campo") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  Solid red(gpu, "#FF0000", 1.0f), green(gpu, "#00FF00", 1.0f), blue(gpu, "#0000FF", 1.0f), white(gpu, "#FFFFFF", 1.0f);
  auto out = open(gpu, f, spec("1080i50"));
  CHECK(out->present(red.srv(), false)); CHECK(out->present(green.srv(), false));      // fila cheia: os dois campos ficam de fora
  CHECK(f.scheduled.size() == 3); CHECK(out->stats().dropped == 1);
  f.complete(bmdOutputFrameCompleted);
  CHECK(out->present(blue.srv(), false)); CHECK(out->present(white.srv(), false));
  REQUIRE(f.scheduled.size() == 3);
  const auto& s = f.scheduled.back();
  CHECK(pixel(s.pixels, 1920, 5, 0) == std::array<int, 4>{255, 0, 0, 255});            // pares: azul (o primeiro campo do frame novo)
  CHECK(pixel(s.pixels, 1920, 5, 1) == std::array<int, 4>{255, 255, 255, 255});        // ímpares: branco
}

TEST_CASE("a marcar o ritmo, espera por lugar na fila") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  std::atomic<bool> done{false};
  std::thread waiter([&] { out->present(c.srv(), true); done = true; });
  std::this_thread::sleep_for(80ms);
  CHECK_FALSE(done);                                                                   // fila cheia: está à espera da placa
  f.complete(bmdOutputFrameCompleted);
  waiter.join();
  CHECK(done); CHECK(f.scheduledCount() == 3);
}

TEST_CASE("sem marcar o ritmo nunca espera; com a fila cheia conta um frame perdido") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  const auto started = std::chrono::steady_clock::now();
  CHECK(out->present(c.srv(), false));
  CHECK(std::chrono::steady_clock::now() - started < 500ms);
  CHECK(out->stats().dropped == 1); CHECK(f.scheduled.size() == 3);
}

TEST_CASE("os contadores vêm da placa") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  auto out = open(gpu, f, spec("1080p50", KeyerMode::External, false, 4));
  f.complete(bmdOutputFrameCompleted); f.complete(bmdOutputFrameDisplayedLate); f.complete(bmdOutputFrameDropped); f.complete(bmdOutputFrameFlushed);
  const OutputStats s = out->stats();
  CHECK(s.delivered == 1); CHECK(s.late == 1); CHECK(s.dropped == 1);
}

TEST_CASE("depois de a placa deixar cair frames, salta para o instante dela") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  f.streamTime = 10 * 1000;                                                            // a placa já vai no frame 10
  f.complete(bmdOutputFrameDropped);
  REQUIRE(out->present(c.srv(), true));
  CHECK(f.scheduled.back().time == 11 * 1000);
  f.complete(bmdOutputFrameCompleted);
  REQUIRE(out->present(c.srv(), true));
  CHECK(f.scheduled.back().time == 12 * 1000);                                         // e daí segue normalmente
}

TEST_CASE("a referência") {
  auto gpu = GpuDevice::create(true);
  { FakeDeckLink f; auto out = open(gpu, f, spec("1080p50")); CHECK(out->stats().reference == Reference::Locked); }
  { FakeDeckLink f; f.options.reference = bmdReferenceUnlocked; auto out = open(gpu, f, spec("1080p50")); CHECK(out->stats().reference == Reference::Unlocked); }
  { FakeDeckLink f; f.options.reference = bmdReferenceNotSupportedByHardware; auto out = open(gpu, f, spec("1080p50")); CHECK(out->stats().reference == Reference::NotApplicable); }
}

TEST_CASE("a referência acompanha a placa com a saída a correr") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  f.options.reference = bmdReferenceUnlocked;
  for (int i = 0; i < 60; i++) { f.complete(bmdOutputFrameCompleted); REQUIRE(out->present(c.srv(), true)); }
  CHECK(out->stats().reference == Reference::Unlocked);
}

TEST_CASE("se a reprodução parar sozinha, a saída fica perdida") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  f.stopPlaybackUnexpectedly();
  CHECK(out->lost()); CHECK_FALSE(out->present(c.srv(), true));
}

TEST_CASE("se agendar falhar, a saída fica perdida e não fica à espera") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  f.complete(bmdOutputFrameCompleted);
  f.options.scheduleResult = E_FAIL;
  CHECK_FALSE(out->present(c.srv(), true)); CHECK(out->lost());
  CHECK_FALSE(out->present(c.srv(), true));
}

TEST_CASE("fechar segue a ordem certa; um frame concluído depois de fechar não faz mal") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  auto out = open(gpu, f, spec("1080p50"));
  out->stop();
  CHECK(tail(f.calls, 4) == std::vector<std::string>{"StopScheduledPlayback", "SetCallback null", "Keyer.Disable", "DisableVideoOutput"});
  CHECK_FALSE(f.videoEnabled); CHECK_FALSE(f.keyerEnabled);
  const auto delivered = out->stats().delivered;
  CHECK(f.complete(bmdOutputFrameFlushed)); CHECK(f.complete(bmdOutputFrameCompleted));
  CHECK(out->stats().delivered == delivered);
  out->stop();                                                                         // fechar duas vezes não repete nada
  CHECK(tail(f.calls, 1) == std::vector<std::string>{"DisableVideoOutput"});
  CHECK(std::count(f.calls.begin(), f.calls.end(), "DisableVideoOutput") == 1);
}

TEST_CASE("destruir a saída com frames por concluir, e concluí-los depois, não rebenta") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  { auto out = open(gpu, f, spec("1080p50")); }
  CHECK(f.scheduled.size() == 3);
  while (f.complete(bmdOutputFrameFlushed)) {}
  CHECK(f.scheduled.empty());
}

TEST_CASE("um present à espera é libertado quando a saída fecha") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  std::atomic<bool> done{false};
  std::thread waiter([&] { out->present(c.srv(), true); done = true; });
  std::this_thread::sleep_for(60ms);
  CHECK_FALSE(done);
  out->stop();
  waiter.join();
  CHECK(done);
}

TEST_CASE("720p: a composição 1920×1080 é ajustada a 1280×720") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid half(gpu, "#FF0000", 0.5f);
  auto out = open(gpu, f, spec("720p50"));
  f.complete(bmdOutputFrameCompleted);
  REQUIRE(out->present(half.srv(), true));
  const auto& s = f.scheduled.back();
  CHECK(s.pixels.size() == 1280u * 720 * 4);
  CHECK(closeTo(pixel(s.pixels, 1280, 640, 360), {0, 0, 128, 128})); CHECK(closeTo(pixel(s.pixels, 1280, 1279, 719), {0, 0, 128, 128}));
}

TEST_CASE("frames estáveis não alocam memória") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#3FC1F2", 0.8f);
  auto out = open(gpu, f, spec("1080i50"));
  f.logCalls = false; f.capturePixels = false;
  for (int i = 0; i < 6; i++) { f.complete(bmdOutputFrameCompleted); REQUIRE(out->present(c.srv(), true)); REQUIRE(out->present(c.srv(), true)); }   // aquece
  AllocScope scope;
  for (int i = 0; i < 30; i++) { f.complete(bmdOutputFrameCompleted); out->present(c.srv(), true); out->present(c.srv(), true); }
  CHECK(scope.count() == 0);
  CHECK(out->stats().delivered >= 30);
}

TEST_CASE("uma saída perdida larga a placa: pára, desliga o keyer e a saída de vídeo") {
  // Senão o último frame ficava keyado no ar até alguém reparar.
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#FFFFFF", 1.0f);
  auto out = open(gpu, f, spec("1080p50"));
  f.complete(bmdOutputFrameCompleted);
  f.options.scheduleResult = E_FAIL;
  CHECK_FALSE(out->present(c.srv(), true));
  CHECK(out->lost()); CHECK_FALSE(f.keyerEnabled); CHECK_FALSE(f.videoEnabled); CHECK_FALSE(f.running);
  CHECK(tail(f.calls, 4) == std::vector<std::string>{"StopScheduledPlayback", "SetCallback null", "Keyer.Disable", "DisableVideoOutput"});
  out->afterLoss(); out->stop();                                                       // já largou: não repete
  CHECK(std::count(f.calls.begin(), f.calls.end(), "DisableVideoOutput") == 1);
  CHECK(out->lost());                                                                  // continua a dizer-se perdida
}

TEST_CASE("a reprodução parou sozinha: quando o ciclo de frames dá por isso, a placa é largada") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  auto out = open(gpu, f, spec("1080p50"));
  out->afterLoss();                                                                    // saída de boa saúde: não faz nada
  CHECK(f.keyerEnabled); CHECK(f.videoEnabled);
  f.stopPlaybackUnexpectedly();
  CHECK(out->lost());
  out->afterLoss();
  CHECK_FALSE(f.keyerEnabled); CHECK_FALSE(f.videoEnabled);
}

TEST_CASE("sem a placa pedir frames, a saída que marca o ritmo dá-se por perdida em cerca de um segundo") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  const auto started = std::chrono::steady_clock::now();
  CHECK_FALSE(out->present(c.srv(), true));                                            // fila cheia e a placa calada
  const auto waited = std::chrono::steady_clock::now() - started;
  CHECK(waited > 700ms); CHECK(waited < 1800ms);
  CHECK(out->lost()); CHECK_FALSE(f.keyerEnabled); CHECK_FALSE(f.videoEnabled);
}

TEST_CASE("um aviso da placa que chegue depois de a saída morrer não lhe toca") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f;
  auto out = open(gpu, f, spec("1080p50"));
  const auto callback = f.callback();                                                  // a placa guarda-o, como guardaria
  REQUIRE(callback);
  IDeckLinkVideoFrame* frame = f.scheduled.front().frame;
  CHECK(callback->ScheduledFrameCompleted(frame, bmdOutputFrameCompleted) == S_OK);    // com a saída viva, conta
  CHECK(out->stats().delivered == 1);
  out.reset();
  CHECK(callback->ScheduledFrameCompleted(frame, bmdOutputFrameCompleted) == S_FALSE); // já não há quem ouça
  CHECK(callback->ScheduledPlaybackHasStopped() == S_FALSE);
}

TEST_CASE("também um frame atrasado faz saltar para o instante da placa") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#000000", 0.0f);
  auto out = open(gpu, f, spec("1080p50"));
  f.streamTime = 7 * 1000;
  f.complete(bmdOutputFrameDisplayedLate);
  REQUIRE(out->present(c.srv(), true));
  CHECK(f.scheduled.back().time == 8 * 1000);
}

TEST_CASE("fechar e voltar a abrir a mesma saída funciona") {
  auto gpu = GpuDevice::create(true); FakeDeckLink f; Solid c(gpu, "#FFFFFF", 1.0f);
  auto out = open(gpu, f, spec("1080p50"));
  out->stop();
  while (f.complete(bmdOutputFrameFlushed)) {}
  REQUIRE(out->start());
  CHECK(std::count(f.calls.begin(), f.calls.end(), "EnableVideoOutput Hp50") == 2);
  CHECK(f.keyerEnabled); CHECK(f.videoEnabled); REQUIRE(f.scheduled.size() == 3);
  CHECK(f.scheduled.front().time == 0);                                                // o relógio da placa recomeça
  f.complete(bmdOutputFrameCompleted);
  REQUIRE(out->present(c.srv(), true));
  CHECK(pixel(f.scheduled.back().pixels, 1920, 10, 10) == std::array<int, 4>{255, 255, 255, 255});
}
