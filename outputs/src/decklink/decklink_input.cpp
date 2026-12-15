#include <smartcg/core/yuv.h>
#include <smartcg/outputs/sdi_input.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include "../input_slot.h"
#include "decklink_api.h"
#include "decklink_devices.h"

namespace smartcg {
namespace {

using Microsoft::WRL::ComPtr;

constexpr int kMaxInputWidth = 960;  // o fundo dos monitores não precisa de mais

std::int64_t persistentIdOf(IDeckLink* device) {
  ComPtr<IDeckLinkProfileAttributes> attributes;
  LONGLONG id = 0;
  if (FAILED(device->QueryInterface(IID_PPV_ARGS(&attributes))) || FAILED(attributes->GetInt(BMDDeckLinkPersistentID, &id))) return 0;
  return id;
}

// Este conector existe como entrada no perfil ativo? (Numa placa em pares, o segundo conector de cada par fica inativo.)
bool activeInput(IDeckLink* device) {
  ComPtr<IDeckLinkProfileAttributes> attributes;
  LONGLONG duplex = 0;
  if (FAILED(device->QueryInterface(IID_PPV_ARGS(&attributes))) || FAILED(attributes->GetInt(BMDDeckLinkDuplex, &duplex))) return true;
  return duplex != bmdDuplexInactive;
}

std::string describe(IDeckLink* device, int index, std::string* model = nullptr) {
  std::string name, modelName;
  BSTR text = nullptr;
  if (SUCCEEDED(device->GetDisplayName(&text))) name = takeBstr(text);
  text = nullptr;
  if (SUCCEEDED(device->GetModelName(&text))) modelName = takeBstr(text);
  if (name.empty()) name = modelName.empty() ? "DeckLink " + std::to_string(index) : modelName;
  if (model) *model = modelName;
  return name;
}

// As placas com entrada, pela ordem do controlador. false se não houver controlador.
bool inputDevices(const DeckLinkSource& source, std::vector<ComPtr<IDeckLink>>& devices) {
  ComPtr<IDeckLinkIterator> iterator;
  if (!source.createIterator || FAILED(source.createIterator(&iterator)) || !iterator) return false;
  ComPtr<IDeckLink> device;
  while (iterator->Next(&device) == S_OK && device) {
    ComPtr<IDeckLinkInput> input;
    if (SUCCEEDED(device.As(&input)) && activeInput(device.Get())) devices.push_back(device);
    device.Reset();
  }
  return true;
}

// A placa chama este objeto de um fio seu sempre que chega um frame. Tem vida própria e só fala com a
// entrada enquanto ela existir: depois de `detach`, as chamadas não fazem nada.
class InputRelay;

}  // namespace

class DeckLinkInputImpl final : public ISdiInput {
 public:
  DeckLinkInputImpl(ComPtr<IDeckLink> device, int index) : device_(std::move(device)), name_(describe(device_.Get(), index)) {}
  ~DeckLinkInputImpl() override;

  bool start(std::string& problem);

  std::string name() const override { return name_; }
  SdiInputStatus status() const override {
    SdiInputStatus s;
    s.signal = signal_.load();
    s.frames = frames_.load();
    const std::lock_guard lock(formatMutex_);
    s.format = format_;
    return s;
  }
  bool copyLatest(SdiInputFrame& out, std::uint64_t after) override { return slot_.copyLatest(out, after); }

  // Chamadas da placa (fio dela).
  void frameArrived(IDeckLinkVideoInputFrame* frame);
  void formatChanged(IDeckLinkDisplayMode* mode, BMDDetectedVideoInputFormatFlags flags);

 private:
  void stop();

  ComPtr<IDeckLink> device_;
  ComPtr<IDeckLinkInput> input_;
  ComPtr<IDeckLinkInputCallback> relay_;
  InputRelay* relayRaw_ = nullptr;  // o mesmo objeto, para o largar (detach)
  std::string name_;
  InputSlot slot_;
  std::atomic<bool> signal_{false}, stopping_{false};
  std::atomic<std::uint64_t> frames_{0};
  mutable std::mutex formatMutex_;
  std::string format_;
  BMDPixelFormat pixelFormat_ = bmdFormat8BitYUV;
};

namespace {

class InputRelay final : public IDeckLinkInputCallback {
 public:
  explicit InputRelay(DeckLinkInputImpl* owner) : owner_(owner) {}
  virtual ~InputRelay() = default;

  void detach() {
    const std::lock_guard lock(mutex_);  // espera por uma chamada que esteja a meio
    owner_ = nullptr;
  }

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    if (!out) return E_POINTER;
    if (iid == IID_IUnknown || iid == IID_IDeckLinkInputCallback) {
      *out = static_cast<IDeckLinkInputCallback*>(this);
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
  HRESULT STDMETHODCALLTYPE VideoInputFormatChanged(BMDVideoInputFormatChangedEvents, IDeckLinkDisplayMode* mode,
                                                    BMDDetectedVideoInputFormatFlags flags) override {
    const std::lock_guard lock(mutex_);
    if (owner_) owner_->formatChanged(mode, flags);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE VideoInputFrameArrived(IDeckLinkVideoInputFrame* frame, IDeckLinkAudioInputPacket*) override {
    const std::lock_guard lock(mutex_);
    if (owner_ && frame) owner_->frameArrived(frame);
    return S_OK;
  }

 private:
  std::atomic<ULONG> refs_{1};
  std::mutex mutex_;
  DeckLinkInputImpl* owner_;
};

// O nome do modo na nossa tabela ("1080i50") não existe aqui: a placa dá o seu ("1080i 50"). Tira-se o espaço.
std::string modeName(IDeckLinkDisplayMode* mode) {
  BSTR text = nullptr;
  if (!mode || FAILED(mode->GetName(&text))) return {};
  std::string name = takeBstr(text);
  std::string compact;
  for (char c : name)
    if (c != ' ') compact += c;
  return compact;
}

}  // namespace

DeckLinkInputImpl::~DeckLinkInputImpl() { stop(); }

bool DeckLinkInputImpl::start(std::string& problem) {
  if (FAILED(device_.As(&input_)) || !input_) {
    problem = "a placa não tem entrada";
    return false;
  }
  relayRaw_ = new InputRelay(this);
  relay_.Attach(relayRaw_);
  if (FAILED(input_->SetCallback(relay_.Get()))) {
    problem = "a placa não aceitou a receção de vídeo";
    return false;
  }
  // Começa num modo qualquer: com deteção de formato a placa muda para o do sinal assim que o vê.
  const HRESULT enabled = input_->EnableVideoInput(bmdModeHD1080i50, pixelFormat_, bmdVideoInputEnableFormatDetection);
  if (FAILED(enabled)) {
    problem = enabled == E_ACCESSDENIED ? "este conector está ocupado por outra aplicação ou por uma saída; use outro conector ou outro perfil da placa"
                                        : "a placa não abriu a entrada (erro " + std::to_string(static_cast<unsigned long>(enabled)) + ")";
    stop();
    return false;
  }
  if (FAILED(input_->StartStreams())) {
    problem = "a placa não começou a receber";
    stop();
    return false;
  }
  return true;
}

void DeckLinkInputImpl::stop() {
  if (stopping_.exchange(true)) return;
  if (input_) {
    input_->StopStreams();
    input_->DisableVideoInput();
    input_->SetCallback(nullptr);
  }
  if (relayRaw_) relayRaw_->detach();
  relayRaw_ = nullptr;
  relay_.Reset();
  input_.Reset();
}

// O sinal mudou de formato: pára, volta a abrir no modo novo e recomeça (como mandam as notas do SDK).
void DeckLinkInputImpl::formatChanged(IDeckLinkDisplayMode* mode, BMDDetectedVideoInputFormatFlags flags) {
  if (!mode || !input_ || stopping_) return;
  pixelFormat_ = (flags & bmdDetectedVideoInputRGB444) ? bmdFormat8BitBGRA : bmdFormat8BitYUV;
  {
    const std::lock_guard lock(formatMutex_);
    format_ = modeName(mode);
  }
  input_->PauseStreams();
  input_->EnableVideoInput(mode->GetDisplayMode(), pixelFormat_, bmdVideoInputEnableFormatDetection);
  input_->FlushStreams();
  input_->StartStreams();
}

void DeckLinkInputImpl::frameArrived(IDeckLinkVideoInputFrame* frame) {
  if (frame->GetFlags() & bmdFrameHasNoInputSource) {
    signal_ = false;
    return;
  }
  // Nas versões novas do SDK os bytes do frame vêm do buffer de vídeo, que se abre para leitura enquanto se converte.
  ComPtr<IDeckLinkVideoBuffer> buffer;
  if (FAILED(frame->QueryInterface(IID_PPV_ARGS(&buffer))) || FAILED(buffer->StartAccess(bmdBufferAccessRead))) return;
  struct AccessGuard {
    IDeckLinkVideoBuffer* buffer;
    ~AccessGuard() { buffer->EndAccess(bmdBufferAccessRead); }
  } guard{buffer.Get()};
  void* bytes = nullptr;
  if (FAILED(buffer->GetBytes(&bytes)) || !bytes) return;
  const int width = static_cast<int>(frame->GetWidth()), height = static_cast<int>(frame->GetHeight());
  const int rowBytes = static_cast<int>(frame->GetRowBytes());
  const int step = inputStep(width, kMaxInputWidth);
  const int outWidth = width / step, outHeight = height / step;
  const auto* src = static_cast<const std::uint8_t*>(bytes);
  if (frame->GetPixelFormat() == bmdFormat8BitBGRA) {
    slot_.publish(outWidth, outHeight, [&](std::uint8_t* dst) {
      for (int y = 0; y < outHeight; y++) {
        const std::uint8_t* row = src + static_cast<std::size_t>(y) * static_cast<std::size_t>(step) * static_cast<std::size_t>(rowBytes);
        for (int x = 0; x < outWidth; x++) {
          std::memcpy(dst, row + static_cast<std::size_t>(x) * static_cast<std::size_t>(step) * 4, 3);
          dst[3] = 255;
          dst += 4;
        }
      }
    });
  } else if (frame->GetPixelFormat() == bmdFormat8BitYUV) {
    slot_.publish(outWidth, outHeight, [&](std::uint8_t* dst) { uyvyToBgra(src, rowBytes, width, height, step, height >= 720, dst); });
  } else {
    return;
  }
  signal_ = true;
  ++frames_;
}

SdiInputs listSdiInputs() {
  const DeckLinkComScope com;
  SdiInputs result;
  std::vector<ComPtr<IDeckLink>> devices;
  if (!inputDevices(systemDeckLink(), devices)) {
    result.availability = SdiAvailability::DriverMissing;
    return result;
  }
  result.availability = SdiAvailability::Ok;
  int index = 0;
  for (const ComPtr<IDeckLink>& device : devices) {
    SdiInputInfo info;
    info.index = ++index;
    info.name = describe(device.Get(), info.index, &info.model);
    info.persistentId = persistentIdOf(device.Get());
    result.devices.push_back(std::move(info));
  }
  return result;
}

std::unique_ptr<ISdiInput> openSdiInput(const SdiInputSpec& spec, std::string& problem) {
  const DeckLinkComScope com;
  std::vector<ComPtr<IDeckLink>> devices;
  if (!inputDevices(systemDeckLink(), devices)) {
    problem = "o controlador Desktop Video da Blackmagic não está instalado";
    return nullptr;
  }
  int found = 0;
  if (spec.persistentId != 0) {
    for (std::size_t i = 0; i < devices.size() && !found; i++)
      if (persistentIdOf(devices[i].Get()) == spec.persistentId) found = static_cast<int>(i) + 1;
    if (!found) {
      problem = "a entrada escolhida (era a " + std::to_string(spec.device) + ") já não está ligada";
      return nullptr;
    }
  } else {
    if (spec.device < 1 || spec.device > static_cast<int>(devices.size())) {
      problem = "a entrada " + std::to_string(spec.device) + " não existe";
      return nullptr;
    }
    found = spec.device;
  }
  auto input = std::make_unique<DeckLinkInputImpl>(devices[static_cast<std::size_t>(found) - 1], found);
  std::string reason;
  if (!input->start(reason)) {
    problem = "entrada " + std::to_string(found) + ": " + reason;
    return nullptr;
  }
  return input;
}

}  // namespace smartcg
