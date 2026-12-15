#include "decklink_output.h"

#include <smartcg/core/fields.h>
#include <smartcg/render/frame_readback.h>
#include <smartcg/render/output_pass.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#include "decklink_devices.h"
#include "frame_pool.h"

namespace smartcg {

using Microsoft::WRL::ComPtr;

namespace {

constexpr auto kCardSilence = std::chrono::seconds(1);       // sem a placa pedir frames durante este tempo, a saída perde-se
constexpr auto kProfileTimeout = std::chrono::seconds(3);    // quanto se espera pela mudança de perfil
constexpr int kReferenceEvery = 25;                          // de quantos em quantos passos se lê a referência

std::string hex(HRESULT hr) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "0x%08lX", static_cast<unsigned long>(hr));
  return buffer;
}

}  // namespace

// A placa chama este objeto de um fio seu sempre que um frame agendado sai. Tem vida própria (contagem de
// referências) e só fala com a saída enquanto ela existir: depois de `detach`, as chamadas não fazem nada.
class CompletionRelay final : public IDeckLinkVideoOutputCallback {
 public:
  explicit CompletionRelay(DeckLinkOutput::Impl* owner) : owner_(owner) {}
  virtual ~CompletionRelay() = default;

  void detach() {
    const std::lock_guard lock(mutex_);  // espera por uma chamada que esteja a meio
    owner_ = nullptr;
  }

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    if (!out) return E_POINTER;
    if (iid == IID_IUnknown || iid == IID_IDeckLinkVideoOutputCallback) {
      *out = static_cast<IDeckLinkVideoOutputCallback*>(this);
      AddRef();
      return S_OK;
    }
    *out = nullptr;
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG left = --refs_;
    if (left == 0) delete this;
    return left;
  }
  HRESULT STDMETHODCALLTYPE ScheduledFrameCompleted(IDeckLinkVideoFrame* frame, BMDOutputFrameCompletionResult result) override;
  HRESULT STDMETHODCALLTYPE ScheduledPlaybackHasStopped() override;

 private:
  std::atomic<ULONG> refs_{1};
  std::mutex mutex_;
  DeckLinkOutput::Impl* owner_;
};

struct DeckLinkOutput::Impl {
  Impl(GpuDevice& g, ComPtr<IDeckLink> d, int index, const SdiSpec& s, const VideoFormat& f)
      : gpu(g), device(std::move(d)), deviceIndex(index), spec(s), format(f), pass(g) {
    spec.queue = std::clamp(spec.queue, kMinSdiQueue, kMaxSdiQueue);
    if (spec.keyer == KeyerMode::Internal) spec.straight = false;  // a placa mistura com a cor já multiplicada pelo alfa
    BSTR text = nullptr;
    if (device && SUCCEEDED(device->GetDisplayName(&text))) displayName = takeBstr(text);
    if (displayName.empty()) displayName = "DeckLink " + std::to_string(deviceIndex);
  }

  GpuDevice& gpu;
  ComPtr<IDeckLink> device;
  const int deviceIndex;
  SdiSpec spec;
  const VideoFormat format;
  std::string displayName, problem;

  ComPtr<IDeckLinkOutput> output;
  ComPtr<IDeckLinkKeyer> keyer;
  ComPtr<CompletionRelay> relay;
  OutputPass pass;
  std::unique_ptr<FrameReadback> readback;
  std::unique_ptr<FramePool> pool;
  BMDTimeValue frameDuration = 0;
  BMDTimeScale timeScale = 0;

  // Só do fio que chama present:
  std::int64_t nextIndex = 0;       // o índice do próximo frame a agendar
  int field = 0;                    // em entrelaçado: 0 = à espera do primeiro campo, 1 = do segundo
  bool skipSecondField = false;     // o primeiro campo ficou de fora: o segundo também fica
  FramePool::Slot filling;          // o frame que está a ser preenchido (entre os dois campos)
  int sinceReference = 0;

  // Partilhado com o fio da placa:
  std::mutex mutex;
  std::condition_variable freed;
  int inFlight = 0;                 // frames agendados que ainda não saíram
  bool stopping = false;
  std::atomic<bool> started{false}, lost{false}, resync{false};
  std::atomic<bool> cardReleased{true};  // a placa já foi largada (ou nunca foi ligada)
  std::atomic<std::uint64_t> delivered{0}, dropped{0}, late{0};
  std::atomic<int> reference{static_cast<int>(Reference::NotApplicable)};

  bool fail(std::string why) {
    problem = std::move(why);
    return false;
  }

  void lose() {
    {
      const std::lock_guard lock(mutex);
      lost = true;
    }
    freed.notify_all();
  }

  bool ensureKeyerProfile();
  void readReference();
  bool schedule(const FramePool::Slot& slot);
  void shutdownCard();

  // Do fio da placa:
  void completed(IDeckLinkVideoFrame* frame, BMDOutputFrameCompletionResult result) {
    switch (result) {
      case bmdOutputFrameCompleted:
        delivered++;
        break;
      case bmdOutputFrameDisplayedLate:
        late++;
        resync = true;
        break;
      case bmdOutputFrameDropped:
        dropped++;
        resync = true;
        break;
      default:  // bmdOutputFrameFlushed: a fila foi despejada ao parar
        break;
    }
    if (pool) pool->release(frame);
    {
      const std::lock_guard lock(mutex);
      if (inFlight > 0) inFlight--;
    }
    freed.notify_all();
  }

  void playbackStopped() {
    bool expected;
    {
      const std::lock_guard lock(mutex);
      expected = stopping;
    }
    if (!expected) lose();  // ninguém pediu para parar: cabo, controlador ou outro programa
  }
};

// Depois de desligado da saída devolve S_FALSE: a placa não quer saber, mas fica claro que ninguém ouviu.
HRESULT CompletionRelay::ScheduledFrameCompleted(IDeckLinkVideoFrame* frame, BMDOutputFrameCompletionResult result) {
  const std::lock_guard lock(mutex_);
  if (!owner_) return S_FALSE;
  owner_->completed(frame, result);
  return S_OK;
}

HRESULT CompletionRelay::ScheduledPlaybackHasStopped() {
  const std::lock_guard lock(mutex_);
  if (!owner_) return S_FALSE;
  owner_->playbackStopped();
  return S_OK;
}

// O keyer só existe nos perfis em que os dois conectores do par pertencem à mesma saída. Se o perfil ativo
// não o tiver, ativa-se um que tenha. A mudança afeta a placa toda.
bool DeckLinkOutput::Impl::ensureKeyerProfile() {
  const bool external = spec.keyer == KeyerMode::External;
  const char* which = external ? "externo" : "interno";
  DeckLinkKeying keying = keyingOf(device.Get());
  if (external ? keying.externalNow : keying.internalNow) return true;
  if (!(external ? keying.external : keying.internal)) return fail(std::string("a placa não tem keyer ") + which);

  const BMDDeckLinkAttributeID wanted = external ? BMDDeckLinkSupportsExternalKeying : BMDDeckLinkSupportsInternalKeying;
  ComPtr<IDeckLinkProfileManager> manager;
  ComPtr<IDeckLinkProfileIterator> profiles;
  if (FAILED(device.As(&manager)) || FAILED(manager->GetProfiles(&profiles)) || !profiles)
    return fail(std::string("não consegui ver os perfis da placa para usar o keyer ") + which);
  ComPtr<IDeckLinkProfile> profile;
  bool activated = false;
  while (!activated && profiles->Next(&profile) == S_OK && profile) {
    ComPtr<IDeckLinkProfileAttributes> attributes;
    BOOL has = FALSE;
    if (FAILED(profile.As(&attributes)) || FAILED(attributes->GetFlag(wanted, &has)) || !has) continue;
    activated = SUCCEEDED(profile->SetActive());
  }
  if (!activated) return fail(std::string("não consegui mudar o perfil da placa para usar o keyer ") + which);

  // A mudança só fica feita quando a placa o disser: espera-se até o perfil ativo mostrar o keyer.
  const auto deadline = std::chrono::steady_clock::now() + kProfileTimeout;
  for (;;) {
    keying = keyingOf(device.Get());
    if (external ? keying.externalNow : keying.internalNow) return true;
    if (std::chrono::steady_clock::now() >= deadline) return fail("a placa não acabou de mudar de perfil a tempo");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
}

void DeckLinkOutput::Impl::readReference() {
  BMDReferenceStatus status = bmdReferenceUnlocked;
  if (!output || FAILED(output->GetReferenceStatus(&status))) return;
  const Reference value = (status & bmdReferenceNotSupportedByHardware) ? Reference::NotApplicable
                          : (status & bmdReferenceLocked)               ? Reference::Locked
                                                                        : Reference::Unlocked;
  reference = static_cast<int>(value);
}

bool DeckLinkOutput::Impl::schedule(const FramePool::Slot& slot) {
  // Se a placa deixou cair ou atrasou frames, o que se ia agendar pode já ter passado: salta-se para o instante dela.
  if (resync.exchange(false)) {
    BMDTimeValue streamTime = 0;
    double speed = 0;
    if (SUCCEEDED(output->GetScheduledStreamTime(timeScale, &streamTime, &speed))) nextIndex = nextScheduleIndex(nextIndex, streamTime, frameDuration);
  }
  {
    const std::lock_guard lock(mutex);
    inFlight++;  // antes de agendar: a placa pode concluir o frame antes de a chamada voltar
  }
  if (FAILED(output->ScheduleVideoFrame(slot.frame, nextIndex * frameDuration, frameDuration, timeScale))) {
    {
      const std::lock_guard lock(mutex);
      inFlight--;
    }
    pool->release(slot.frame);
    lose();
    return false;
  }
  nextIndex++;
  return true;
}

// Larga a placa: pára a reprodução, deixa de ouvir os avisos, desliga o keyer e a saída de vídeo. Só uma vez.
void DeckLinkOutput::Impl::shutdownCard() {
  if (cardReleased.exchange(true)) return;
  {
    const std::lock_guard lock(mutex);
    stopping = true;  // a paragem que vem a seguir foi pedida por nós
  }
  if (output) {
    output->StopScheduledPlayback(0, nullptr, 0);
    if (relay) relay->detach();
    output->SetScheduledFrameCompletionCallback(nullptr);
  }
  if (keyer) keyer->Disable();
  if (output) output->DisableVideoOutput();
}

DeckLinkOutput::DeckLinkOutput(GpuDevice& gpu, ComPtr<IDeckLink> device, int deviceIndex, const SdiSpec& spec, const VideoFormat& format)
    : impl_(std::make_unique<Impl>(gpu, std::move(device), deviceIndex, spec, format)) {}

DeckLinkOutput::~DeckLinkOutput() { stop(); }

std::string DeckLinkOutput::name() const {
  return impl_->displayName + " · " + std::string(impl_->format.id) + (impl_->spec.keyer == KeyerMode::External ? " · key externo" : " · key interno");
}

OutputColor DeckLinkOutput::color() const { return impl_->spec.color; }
OutputContent DeckLinkOutput::content() const { return impl_->spec.straight ? OutputContent::FillKeyStraight : OutputContent::FillKey; }
FrameRate DeckLinkOutput::rate() const { return impl_->format.tick; }
int DeckLinkOutput::deviceIndex() const { return impl_->deviceIndex; }
std::string DeckLinkOutput::format() const { return std::string(impl_->format.id); }
bool DeckLinkOutput::lost() const { return impl_->lost; }
std::string DeckLinkOutput::problem() const { return impl_->problem; }

OutputStats DeckLinkOutput::stats() const {
  return {impl_->delivered, impl_->dropped, impl_->late, static_cast<Reference>(impl_->reference.load())};
}

bool DeckLinkOutput::start() {
  Impl& s = *impl_;
  if (s.started) return true;
  if (!s.device) return s.fail("a placa não existe");
  const BMDDisplayMode mode = displayModeOf(s.format);
  const std::string id(s.format.id);
  if (mode == bmdModeUnknown) return s.fail("o formato " + id + " não existe nas placas DeckLink");
  if (!s.ensureKeyerProfile()) return false;
  // As interfaces pedem-se depois de o perfil estar certo: uma mudança de perfil pode trocá-las.
  s.output.Reset();
  s.keyer.Reset();
  if (FAILED(s.device.As(&s.output)) || !s.output) return s.fail("a placa não tem saída de vídeo");
  if (FAILED(s.device.As(&s.keyer)) || !s.keyer) return s.fail("a placa não tem keyer");

  BMDDisplayMode actual = bmdModeUnknown;
  BOOL supported = FALSE;
  if (FAILED(s.output->DoesSupportVideoMode(bmdVideoConnectionUnspecified, mode, bmdFormat8BitBGRA, bmdNoVideoOutputConversion,
                                            bmdSupportedVideoModeKeying, &actual, &supported)) ||
      !supported)
    return s.fail("o formato " + id + " não é suportado com keyer nesta placa");

  ComPtr<IDeckLinkDisplayMode> displayMode;
  if (FAILED(s.output->GetDisplayMode(mode, &displayMode)) || !displayMode ||
      FAILED(displayMode->GetFrameRate(&s.frameDuration, &s.timeScale)) || s.frameDuration <= 0 || s.timeScale <= 0)
    return s.fail("a placa não deu a cadência do formato " + id);
  const int width = static_cast<int>(displayMode->GetWidth()), height = static_cast<int>(displayMode->GetHeight());

  // O alvo de leitura é nosso: se faltar, ainda não se mexeu na placa.
  try {
    s.readback = std::make_unique<FrameReadback>(s.gpu, width, height);
  } catch (const std::exception& e) {
    return s.fail(e.what());
  }

  const HRESULT enabled = s.output->EnableVideoOutput(mode, bmdVideoOutputFlagDefault);
  if (FAILED(enabled))
    return s.fail("não consegui ligar a saída de vídeo: a placa pode estar a ser usada por outro programa (" + hex(enabled) + ")");
  if (FAILED(s.keyer->Enable(s.spec.keyer == KeyerMode::External ? TRUE : FALSE))) {
    s.output->DisableVideoOutput();
    return s.fail("não consegui ligar o keyer da placa");
  }
  s.keyer->SetLevel(255);
  s.cardReleased = false;  // a partir daqui há uma placa ligada para largar

  // Os frames criam-se com a saída já ligada, como nos exemplos do SDK.
  try {
    s.pool = std::make_unique<FramePool>(s.output.Get(), width, height, s.spec.queue + 2);
  } catch (const std::exception& e) {
    s.shutdownCard();
    return s.fail(e.what());
  }

  {
    const std::lock_guard lock(s.mutex);
    s.inFlight = 0;
    s.stopping = false;
  }
  s.lost = false;
  s.resync = false;
  s.nextIndex = 0;
  s.field = 0;
  s.skipSecondField = false;
  s.relay.Attach(new CompletionRelay(&s));
  s.output->SetScheduledFrameCompletionCallback(s.relay.Get());

  // A fila inicial: frames transparentes, para a placa arrancar já com folga.
  bool queued = true;
  for (int i = 0; queued && i < s.spec.queue; i++) {
    FramePool::Slot slot;
    queued = s.pool->acquire(slot);
    if (!queued) break;
    std::memset(slot.bytes, 0, s.pool->stride() * static_cast<std::size_t>(height));
    queued = s.schedule(slot);
  }
  if (!queued || FAILED(s.output->StartScheduledPlayback(0, s.timeScale, 1.0))) {
    s.shutdownCard();
    s.relay.Reset();
    s.pool.reset();
    return s.fail("a placa não arrancou a reprodução");
  }

  s.readReference();
  s.sinceReference = 0;
  s.started = true;
  s.problem.clear();
  return true;
}

void DeckLinkOutput::stop() {
  Impl& s = *impl_;
  if (!s.started) return;
  s.started = false;
  {
    const std::lock_guard lock(s.mutex);
    s.stopping = true;
  }
  s.freed.notify_all();  // liberta um present que esteja à espera da placa
  s.shutdownCard();      // não faz nada se a saída se perdeu e já largou a placa
  s.relay.Reset();
  // O pool fica: um present que ainda esteja a sair pode estar a usá-lo. Vai-se com a saída.
}

bool DeckLinkOutput::present(ID3D11ShaderResourceView* composite, bool waitForClock) {
  Impl& s = *impl_;
  if (s.lost) return false;
  if (!s.started) return false;

  if (++s.sinceReference >= kReferenceEvery) {
    s.sinceReference = 0;
    s.readReference();
  }

  const bool interlaced = s.format.interlaced;
  const bool firstStep = !interlaced || s.field == 0;

  if (firstStep) {
    // Um frame novo precisa de lugar na fila da placa.
    {
      std::unique_lock lock(s.mutex);
      const auto room = [&] { return s.inFlight < s.spec.queue || s.lost || s.stopping; };
      if (waitForClock) {
        if (!s.freed.wait_for(lock, kCardSilence, room)) {
          lock.unlock();
          s.lose();  // a placa deixou de pedir frames
          s.shutdownCard();
          return false;
        }
      }
      if (s.lost) return false;
      if (s.stopping) return true;
      if (s.inFlight >= s.spec.queue) {  // só acontece sem marcar o ritmo: o frame fica de fora
        lock.unlock();
        s.dropped++;
        s.skipSecondField = interlaced;
        if (interlaced) s.field = 1;
        return true;
      }
    }
    if (!s.pool->acquire(s.filling)) {
      s.dropped++;
      s.skipSecondField = interlaced;
      if (interlaced) s.field = 1;
      return true;
    }
  } else if (s.skipSecondField) {
    s.skipSecondField = false;
    s.field = 0;
    return true;
  }

  s.pass.render(composite, s.readback->target(), s.readback->width(), s.readback->height(), content(), s.spec.color);
  if (!s.readback->read(s.filling.bytes, s.pool->stride(), interlaced ? s.field : -1)) {
    s.pool->release(s.filling.frame);
    s.lose();  // a gráfica falhou
    s.shutdownCard();
    return false;
  }

  if (interlaced && s.field == 0) {
    s.field = 1;  // falta o segundo campo
    return true;
  }
  s.field = 0;
  if (!s.schedule(s.filling)) {
    s.shutdownCard();  // perdida: o último frame não pode ficar no ar
    return false;
  }
  return true;
}

void DeckLinkOutput::afterLoss() {
  if (impl_->lost) impl_->shutdownCard();
}

}  // namespace smartcg
