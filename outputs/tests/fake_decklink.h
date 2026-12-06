#pragma once

// Uma placa DeckLink simulada para os testes: implementa as interfaces COM do SDK com o comportamento
// que a documentação descreve, regista as chamadas pela ordem em que chegam e deixa o teste decidir
// quando cada frame agendado "sai". Não substitui a validação com uma placa real.

#include <smartcg/render/strings.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "decklink/decklink_api.h"

namespace smartcg::testing {

using Microsoft::WRL::ComPtr;

inline std::string fourcc(unsigned int value) {
  return {static_cast<char>(value >> 24), static_cast<char>(value >> 16), static_cast<char>(value >> 8), static_cast<char>(value)};
}

struct FakeModeInfo {
  BMDDisplayMode mode;
  long width, height;
  BMDTimeValue duration;
  BMDTimeScale scale;
  BMDFieldDominance dominance;
};

inline const FakeModeInfo* fakeMode(BMDDisplayMode mode) {
  static const FakeModeInfo modes[] = {
      {bmdModeHD1080p50, 1920, 1080, 1000, 50000, bmdProgressiveFrame},   {bmdModeHD1080p5994, 1920, 1080, 1001, 60000, bmdProgressiveFrame},
      {bmdModeHD1080p6000, 1920, 1080, 1000, 60000, bmdProgressiveFrame}, {bmdModeHD1080p25, 1920, 1080, 1000, 25000, bmdProgressiveFrame},
      {bmdModeHD1080p2997, 1920, 1080, 1001, 30000, bmdProgressiveFrame}, {bmdModeHD1080p30, 1920, 1080, 1000, 30000, bmdProgressiveFrame},
      {bmdModeHD1080i50, 1920, 1080, 1000, 25000, bmdUpperFieldFirst},    {bmdModeHD1080i5994, 1920, 1080, 1001, 30000, bmdUpperFieldFirst},
      {bmdModeHD720p50, 1280, 720, 1000, 50000, bmdProgressiveFrame},     {bmdModeHD720p5994, 1280, 720, 1001, 60000, bmdProgressiveFrame},
      {bmdModeHD720p60, 1280, 720, 1000, 60000, bmdProgressiveFrame},
  };
  for (const FakeModeInfo& info : modes)
    if (info.mode == mode) return &info;
  return nullptr;
}

// Contagem de referências para objetos criados com new.
#define SMARTCG_FAKE_REFCOUNT                                                    \
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }                  \
  ULONG STDMETHODCALLTYPE Release() override {                                   \
    const ULONG left = --refs_;                                                  \
    if (left == 0) delete this;                                                  \
    return left;                                                                 \
  }                                                                              \
  std::atomic<ULONG> refs_{1};

class FakeDisplayMode final : public IDeckLinkDisplayMode {
 public:
  explicit FakeDisplayMode(const FakeModeInfo& info) : info_(info) {}
  virtual ~FakeDisplayMode() = default;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    if (iid == IID_IUnknown || iid == IID_IDeckLinkDisplayMode) {
      *out = static_cast<IDeckLinkDisplayMode*>(this);
      AddRef();
      return S_OK;
    }
    *out = nullptr;
    return E_NOINTERFACE;
  }
  SMARTCG_FAKE_REFCOUNT
  HRESULT STDMETHODCALLTYPE GetName(BSTR* name) override {
    *name = SysAllocString(widen(fourcc(info_.mode)).c_str());
    return S_OK;
  }
  BMDDisplayMode STDMETHODCALLTYPE GetDisplayMode() override { return info_.mode; }
  long STDMETHODCALLTYPE GetWidth() override { return info_.width; }
  long STDMETHODCALLTYPE GetHeight() override { return info_.height; }
  HRESULT STDMETHODCALLTYPE GetFrameRate(BMDTimeValue* frameDuration, BMDTimeScale* timeScale) override {
    *frameDuration = info_.duration;
    *timeScale = info_.scale;
    return S_OK;
  }
  BMDFieldDominance STDMETHODCALLTYPE GetFieldDominance() override { return info_.dominance; }
  BMDDisplayModeFlags STDMETHODCALLTYPE GetFlags() override { return 0; }

 private:
  FakeModeInfo info_;
};

// Um frame criado pela "placa" sobre um buffer de quem pede.
class FakeFrame final : public IDeckLinkMutableVideoFrame {
 public:
  FakeFrame(int width, int height, int rowBytes, BMDPixelFormat format, BMDFrameFlags flags, IDeckLinkVideoBuffer* buffer)
      : width_(width), height_(height), rowBytes_(rowBytes), format_(format), flags_(flags), buffer_(buffer) {}
  virtual ~FakeFrame() = default;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    if (iid == IID_IUnknown || iid == IID_IDeckLinkVideoFrame || iid == IID_IDeckLinkMutableVideoFrame) {
      *out = static_cast<IDeckLinkMutableVideoFrame*>(this);
      AddRef();
      return S_OK;
    }
    if (iid == IID_IDeckLinkVideoBuffer && buffer_) {
      *out = buffer_.Get();
      buffer_->AddRef();
      return S_OK;
    }
    *out = nullptr;
    return E_NOINTERFACE;
  }
  SMARTCG_FAKE_REFCOUNT
  long STDMETHODCALLTYPE GetWidth() override { return width_; }
  long STDMETHODCALLTYPE GetHeight() override { return height_; }
  long STDMETHODCALLTYPE GetRowBytes() override { return rowBytes_; }
  BMDPixelFormat STDMETHODCALLTYPE GetPixelFormat() override { return format_; }
  BMDFrameFlags STDMETHODCALLTYPE GetFlags() override { return flags_; }
  HRESULT STDMETHODCALLTYPE GetTimecode(BMDTimecodeFormat, IDeckLinkTimecode**) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE GetAncillaryData(IDeckLinkVideoFrameAncillary**) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE SetFlags(BMDFrameFlags flags) override {
    flags_ = flags;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetTimecode(BMDTimecodeFormat, IDeckLinkTimecode*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE SetTimecodeFromComponents(BMDTimecodeFormat, unsigned char, unsigned char, unsigned char, unsigned char,
                                                      BMDTimecodeFlags) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE SetAncillaryData(IDeckLinkVideoFrameAncillary*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE SetTimecodeUserBits(BMDTimecodeFormat, BMDTimecodeUserBits) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE SetInterfaceProvider(REFIID, IUnknown*) override { return E_NOTIMPL; }

 private:
  int width_, height_, rowBytes_;
  BMDPixelFormat format_;
  BMDFrameFlags flags_;
  ComPtr<IDeckLinkVideoBuffer> buffer_;
};

struct FakeDeckLinkOptions {
  std::wstring model = L"DeckLink Duo 2", name = L"DeckLink Duo 2 (1)";
  std::int64_t persistentId = 1001;
  bool hasOutput = true, hasKeyer = true, externalKey = true, internalKey = true, referenceInput = true;
  std::vector<BMDDisplayMode> keyingModes = {bmdModeHD1080i50, bmdModeHD1080p50, bmdModeHD720p50};
  bool keyerNeedsProfile = false;  // o perfil ativo não tem keyer; há outro que tem
  bool inactiveWithKeyer = false;  // no perfil com keyer este sub-dispositivo fica inativo (o segundo conector de um par)
  HRESULT enableVideoOutputResult = S_OK, scheduleResult = S_OK, keyerEnableResult = S_OK;
  BMDReferenceStatus reference = bmdReferenceLocked;
};

// A placa. Vive na pilha do teste: a contagem de referências conta mas não a destrói.
class FakeDeckLink final : public IDeckLink,
                           public IDeckLinkOutput,
                           public IDeckLinkKeyer,
                           public IDeckLinkProfileAttributes,
                           public IDeckLinkProfileManager {
 public:
  FakeDeckLinkOptions options;

  // O que o teste observa e comanda:
  std::vector<std::string> calls;  // "EnableVideoOutput Hp50", "Keyer.Enable external", …
  bool logCalls = true;            // desligar nos testes de alocações
  bool capturePixels = true;       // idem: guardar uma cópia dos píxeis de cada frame agendado
  struct Scheduled {
    IDeckLinkVideoFrame* frame;
    BMDTimeValue time, duration;
    BMDTimeScale scale;
    std::vector<std::uint8_t> pixels;  // os píxeis no momento em que foi agendado (linhas de largura × 4)
  };
  std::vector<Scheduled> scheduled;    // por concluir, do mais antigo ao mais novo
  std::atomic<BMDTimeValue> streamTime{0};  // o que GetScheduledStreamTime devolve
  std::atomic<bool> running{false}, videoEnabled{false}, keyerEnabled{false};

  FakeDeckLink() {
    scheduled.reserve(64);
    keyerProfile_.owner = this;
    keyerProfile_.withKeyer = true;
    plainProfile_.owner = this;
    plainProfile_.withKeyer = false;
  }
  virtual ~FakeDeckLink() {
    for (Scheduled& entry : scheduled) entry.frame->Release();
  }

  // Conclui o frame agendado mais antigo, a partir do fio que chama. false se não houver nenhum.
  bool complete(BMDOutputFrameCompletionResult result) {
    Scheduled entry{};
    ComPtr<IDeckLinkVideoOutputCallback> callback;
    {
      const std::lock_guard lock(mutex_);
      if (scheduled.empty()) return false;
      entry = std::move(scheduled.front());
      scheduled.erase(scheduled.begin());
      callback = callback_;
    }
    if (callback) callback->ScheduledFrameCompleted(entry.frame, result);
    entry.frame->Release();
    return true;
  }

  // A reprodução pára sem ninguém pedir (cabo, controlador, outra aplicação).
  void stopPlaybackUnexpectedly() {
    ComPtr<IDeckLinkVideoOutputCallback> callback;
    {
      const std::lock_guard lock(mutex_);
      running = false;
      callback = callback_;
    }
    if (callback) callback->ScheduledPlaybackHasStopped();
  }

  // O callback que a saída registou, para o teste o chamar como a placa faria (mesmo depois de a saída morrer).
  ComPtr<IDeckLinkVideoOutputCallback> callback() {
    const std::lock_guard lock(mutex_);
    return callback_;
  }

  LONGLONG duplexFor(bool profileHasKeyer) const {
    return profileHasKeyer ? (options.inactiveWithKeyer ? bmdDuplexInactive : bmdDuplexFull) : bmdDuplexHalf;
  }

  std::size_t scheduledCount() {
    const std::lock_guard lock(mutex_);
    return scheduled.size();
  }

  bool activeProfileHasKeyer() const { return !options.keyerNeedsProfile || keyerProfileActive_; }

  // IUnknown
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    *out = nullptr;
    if (iid == IID_IUnknown || iid == IID_IDeckLink) *out = static_cast<IDeckLink*>(this);
    else if (iid == IID_IDeckLinkOutput && options.hasOutput) *out = static_cast<IDeckLinkOutput*>(this);
    else if (iid == IID_IDeckLinkKeyer && options.hasKeyer) *out = static_cast<IDeckLinkKeyer*>(this);
    else if (iid == IID_IDeckLinkProfileAttributes) *out = static_cast<IDeckLinkProfileAttributes*>(this);
    else if (iid == IID_IDeckLinkProfileManager && options.keyerNeedsProfile) *out = static_cast<IDeckLinkProfileManager*>(this);
    if (!*out) return E_NOINTERFACE;
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
  ULONG STDMETHODCALLTYPE Release() override { return --refs_; }

  // IDeckLink
  HRESULT STDMETHODCALLTYPE GetModelName(BSTR* modelName) override {
    *modelName = SysAllocString(options.model.c_str());
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetDisplayName(BSTR* displayName) override {
    *displayName = SysAllocString(options.name.c_str());
    return S_OK;
  }

  // IDeckLinkProfileAttributes (do perfil ativo)
  HRESULT STDMETHODCALLTYPE GetFlag(BMDDeckLinkAttributeID id, BOOL* value) override { return flagFor(id, activeProfileHasKeyer(), value); }
  HRESULT STDMETHODCALLTYPE GetInt(BMDDeckLinkAttributeID id, LONGLONG* value) override {
    if (id == BMDDeckLinkPersistentID) {
      if (options.persistentId == 0) return E_NOTIMPL;
      *value = options.persistentId;
      return S_OK;
    }
    if (id == BMDDeckLinkVideoIOSupport) {
      *value = options.hasOutput ? bmdDeviceSupportsPlayback : bmdDeviceSupportsCapture;
      return S_OK;
    }
    if (id == BMDDeckLinkProfileID) {
      *value = activeProfileHasKeyer() ? bmdProfileOneSubDeviceFullDuplex : bmdProfileTwoSubDevicesHalfDuplex;
      return S_OK;
    }
    if (id == BMDDeckLinkDuplex) {
      *value = duplexFor(activeProfileHasKeyer());
      return S_OK;
    }
    return E_INVALIDARG;
  }
  HRESULT STDMETHODCALLTYPE GetFloat(BMDDeckLinkAttributeID, double*) override { return E_INVALIDARG; }
  HRESULT STDMETHODCALLTYPE GetString(BMDDeckLinkAttributeID, BSTR*) override { return E_INVALIDARG; }
  HRESULT STDMETHODCALLTYPE GetStringWithParam(BMDDeckLinkAttributeID, ULONGLONG, BSTR*) override { return E_INVALIDARG; }

  // IDeckLinkProfileManager
  HRESULT STDMETHODCALLTYPE GetProfiles(IDeckLinkProfileIterator** iterator) override {
    *iterator = new ProfileIterator(this);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetProfile(BMDProfileID id, IDeckLinkProfile** profile) override {
    *profile = id == bmdProfileOneSubDeviceFullDuplex ? static_cast<IDeckLinkProfile*>(&keyerProfile_)
                                                      : id == bmdProfileTwoSubDevicesHalfDuplex ? static_cast<IDeckLinkProfile*>(&plainProfile_) : nullptr;
    return *profile ? S_OK : E_INVALIDARG;
  }
  HRESULT STDMETHODCALLTYPE SetCallback(IDeckLinkProfileCallback*) override { return S_OK; }

  // IDeckLinkKeyer
  HRESULT STDMETHODCALLTYPE Enable(BOOL isExternal) override {
    log(isExternal ? "Keyer.Enable external" : "Keyer.Enable internal");
    if (FAILED(options.keyerEnableResult)) return options.keyerEnableResult;
    if (!activeProfileHasKeyer() || !(isExternal ? options.externalKey : options.internalKey)) return E_FAIL;
    keyerEnabled = true;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetLevel(unsigned char level) override {
    if (logCalls) log("Keyer.SetLevel " + std::to_string(level));
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE RampUp(unsigned int) override { return S_OK; }
  HRESULT STDMETHODCALLTYPE RampDown(unsigned int) override { return S_OK; }
  HRESULT STDMETHODCALLTYPE Disable() override {
    log("Keyer.Disable");
    keyerEnabled = false;
    return S_OK;
  }

  // IDeckLinkOutput
  HRESULT STDMETHODCALLTYPE DoesSupportVideoMode(BMDVideoConnection, BMDDisplayMode mode, BMDPixelFormat format, BMDVideoOutputConversionMode,
                                                 BMDSupportedVideoModeFlags flags, BMDDisplayMode* actualMode, BOOL* supported) override {
    const bool keying = (flags & bmdSupportedVideoModeKeying) != 0;
    if (logCalls)
      log("DoesSupportVideoMode " + fourcc(mode) + (format == bmdFormat8BitBGRA ? " BGRA" : " ?") + (keying ? " keying" : ""));
    bool ok = fakeMode(mode) != nullptr && (format == bmdFormat8BitBGRA || format == bmdFormatUnspecified);
    if (keying) {
      bool listed = false;
      for (BMDDisplayMode candidate : options.keyingModes) listed = listed || candidate == mode;
      ok = ok && listed && (activeProfileHasKeyer() || (flags & bmdSupportedVideoModeInAnyProfile) != 0);
    }
    if (actualMode) *actualMode = mode;
    *supported = ok ? TRUE : FALSE;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetDisplayMode(BMDDisplayMode mode, IDeckLinkDisplayMode** result) override {
    const FakeModeInfo* info = fakeMode(mode);
    *result = info ? new FakeDisplayMode(*info) : nullptr;
    return info ? S_OK : E_INVALIDARG;
  }
  HRESULT STDMETHODCALLTYPE GetDisplayModeIterator(IDeckLinkDisplayModeIterator**) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE SetScreenPreviewCallback(IDeckLinkScreenPreviewCallback*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE EnableVideoOutput(BMDDisplayMode mode, BMDVideoOutputFlags) override {
    if (logCalls) log("EnableVideoOutput " + fourcc(mode));
    if (FAILED(options.enableVideoOutputResult)) return options.enableVideoOutputResult;
    videoEnabled = true;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE DisableVideoOutput() override {
    log("DisableVideoOutput");
    videoEnabled = false;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE CreateVideoFrame(int, int, int, BMDPixelFormat, BMDFrameFlags, IDeckLinkMutableVideoFrame**) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE CreateVideoFrameWithBuffer(int width, int height, int rowBytes, BMDPixelFormat format, BMDFrameFlags flags,
                                                       IDeckLinkVideoBuffer* buffer, IDeckLinkMutableVideoFrame** outFrame) override {
    if (!buffer || width < 1 || height < 1 || rowBytes < width * 4) return E_INVALIDARG;
    *outFrame = new FakeFrame(width, height, rowBytes, format, flags, buffer);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE RowBytesForPixelFormat(BMDPixelFormat format, int width, int* rowBytes) override {
    if (format != bmdFormat8BitBGRA) return E_INVALIDARG;
    *rowBytes = width * 4;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE CreateAncillaryData(BMDPixelFormat, IDeckLinkVideoFrameAncillary**) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE DisplayVideoFrameSync(IDeckLinkVideoFrame*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE ScheduleVideoFrame(IDeckLinkVideoFrame* frame, BMDTimeValue time, BMDTimeValue duration, BMDTimeScale scale) override {
    if (FAILED(options.scheduleResult)) return options.scheduleResult;
    if (!frame || duration <= 0) return E_INVALIDARG;
    if (logCalls) log("ScheduleVideoFrame " + std::to_string(time / duration));
    Scheduled entry{frame, time, duration, scale, {}};
    if (capturePixels) {
      ComPtr<IDeckLinkVideoBuffer> buffer;
      if (SUCCEEDED(frame->QueryInterface(IID_IDeckLinkVideoBuffer, reinterpret_cast<void**>(buffer.GetAddressOf()))) && buffer) {
        void* bytes = nullptr;
        buffer->StartAccess(bmdBufferAccessRead);
        if (SUCCEEDED(buffer->GetBytes(&bytes)) && bytes) {
          const auto rowBytes = static_cast<std::size_t>(frame->GetWidth()) * 4;
          const auto stride = static_cast<std::size_t>(frame->GetRowBytes());
          const auto height = static_cast<std::size_t>(frame->GetHeight());
          entry.pixels.resize(rowBytes * height);
          for (std::size_t y = 0; y < height; y++)
            std::memcpy(entry.pixels.data() + y * rowBytes, static_cast<const std::uint8_t*>(bytes) + y * stride, rowBytes);
        }
        buffer->EndAccess(bmdBufferAccessRead);
      }
    }
    frame->AddRef();
    const std::lock_guard lock(mutex_);
    scheduled.push_back(std::move(entry));
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetScheduledFrameCompletionCallback(IDeckLinkVideoOutputCallback* callback) override {
    log(callback ? "SetCallback set" : "SetCallback null");
    const std::lock_guard lock(mutex_);
    callback_ = callback;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetBufferedVideoFrameCount(unsigned int* count) override {
    *count = static_cast<unsigned int>(scheduledCount());
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE EnableAudioOutput(BMDAudioSampleRate, BMDAudioSampleType, unsigned int, BMDAudioOutputStreamType) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE DisableAudioOutput() override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE WriteAudioSamplesSync(void*, unsigned int, unsigned int*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE BeginAudioPreroll() override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE EndAudioPreroll() override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE ScheduleAudioSamples(void*, unsigned int, BMDTimeValue, BMDTimeScale, unsigned int*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE GetBufferedAudioSampleFrameCount(unsigned int*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE FlushBufferedAudioSamples() override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE SetAudioCallback(IDeckLinkAudioOutputCallback*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE StartScheduledPlayback(BMDTimeValue, BMDTimeScale, double) override {
    log("StartScheduledPlayback");
    running = true;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE StopScheduledPlayback(BMDTimeValue, BMDTimeValue* actualStopTime, BMDTimeScale) override {
    log("StopScheduledPlayback");
    running = false;
    if (actualStopTime) *actualStopTime = 0;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE IsScheduledPlaybackRunning(BOOL* active) override {
    *active = running ? TRUE : FALSE;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetScheduledStreamTime(BMDTimeScale, BMDTimeValue* time, double* speed) override {
    if (time) *time = streamTime;
    if (speed) *speed = 1.0;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetReferenceStatus(BMDReferenceStatus* status) override {
    *status = options.reference;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetHardwareReferenceClock(BMDTimeScale, BMDTimeValue*, BMDTimeValue*, BMDTimeValue*) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE GetFrameCompletionReferenceTimestamp(IDeckLinkVideoFrame*, BMDTimeScale, BMDTimeValue*) override { return E_NOTIMPL; }

 private:
  // Um perfil da placa: com keyer (os dois conectores do par na mesma saída) ou sem ele (conectores independentes).
  struct Profile final : IDeckLinkProfile, IDeckLinkProfileAttributes {
    FakeDeckLink* owner = nullptr;
    bool withKeyer = false;
    virtual ~Profile() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
      *out = nullptr;
      if (iid == IID_IUnknown || iid == IID_IDeckLinkProfile) *out = static_cast<IDeckLinkProfile*>(this);
      else if (iid == IID_IDeckLinkProfileAttributes) *out = static_cast<IDeckLinkProfileAttributes*>(this);
      return *out ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetDevice(IDeckLink** device) override {
      *device = owner;
      owner->AddRef();
      return S_OK;
    }
    HRESULT STDMETHODCALLTYPE IsActive(BOOL* active) override {
      *active = owner->keyerProfileActive_ == withKeyer ? TRUE : FALSE;
      return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetActive() override {
      owner->log(withKeyer ? "Profile.SetActive keyer" : "Profile.SetActive plain");
      owner->keyerProfileActive_ = withKeyer;
      return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPeers(IDeckLinkProfileIterator**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetFlag(BMDDeckLinkAttributeID id, BOOL* value) override { return owner->flagFor(id, withKeyer, value); }
    HRESULT STDMETHODCALLTYPE GetInt(BMDDeckLinkAttributeID id, LONGLONG* value) override {
      if (id == BMDDeckLinkDuplex) {
        *value = owner->duplexFor(withKeyer);
        return S_OK;
      }
      if (id != BMDDeckLinkProfileID) return E_INVALIDARG;
      *value = withKeyer ? bmdProfileOneSubDeviceFullDuplex : bmdProfileTwoSubDevicesHalfDuplex;
      return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetFloat(BMDDeckLinkAttributeID, double*) override { return E_INVALIDARG; }
    HRESULT STDMETHODCALLTYPE GetString(BMDDeckLinkAttributeID, BSTR*) override { return E_INVALIDARG; }
    HRESULT STDMETHODCALLTYPE GetStringWithParam(BMDDeckLinkAttributeID, ULONGLONG, BSTR*) override { return E_INVALIDARG; }
  };

  class ProfileIterator final : public IDeckLinkProfileIterator {
   public:
    explicit ProfileIterator(FakeDeckLink* owner) : owner_(owner) {}
    virtual ~ProfileIterator() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
      if (iid == IID_IUnknown || iid == IID_IDeckLinkProfileIterator) {
        *out = this;
        AddRef();
        return S_OK;
      }
      *out = nullptr;
      return E_NOINTERFACE;
    }
    SMARTCG_FAKE_REFCOUNT
    HRESULT STDMETHODCALLTYPE Next(IDeckLinkProfile** profile) override {
      *profile = next_ == 0 ? static_cast<IDeckLinkProfile*>(&owner_->plainProfile_) : next_ == 1 ? static_cast<IDeckLinkProfile*>(&owner_->keyerProfile_) : nullptr;
      next_++;
      return *profile ? S_OK : S_FALSE;
    }

   private:
    FakeDeckLink* owner_;
    int next_ = 0;
  };

  HRESULT flagFor(BMDDeckLinkAttributeID id, bool profileHasKeyer, BOOL* value) const {
    if (id == BMDDeckLinkSupportsExternalKeying) *value = options.hasKeyer && options.externalKey && profileHasKeyer;
    else if (id == BMDDeckLinkSupportsInternalKeying) *value = options.hasKeyer && options.internalKey && profileHasKeyer;
    else if (id == BMDDeckLinkHasReferenceInput) *value = options.referenceInput;
    else return E_INVALIDARG;
    return S_OK;
  }

  void log(std::string call) {
    if (!logCalls) return;
    const std::lock_guard lock(logMutex_);
    calls.push_back(std::move(call));
  }

  std::atomic<ULONG> refs_{1};
  std::mutex mutex_, logMutex_;
  ComPtr<IDeckLinkVideoOutputCallback> callback_;
  Profile keyerProfile_, plainProfile_;
  std::atomic<bool> keyerProfileActive_{false};
};

// Enumera estas placas pela ordem dada.
class FakeIterator final : public IDeckLinkIterator {
 public:
  explicit FakeIterator(std::vector<FakeDeckLink*> devices) : devices_(std::move(devices)) {}
  virtual ~FakeIterator() = default;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    if (iid == IID_IUnknown || iid == IID_IDeckLinkIterator) {
      *out = this;
      AddRef();
      return S_OK;
    }
    *out = nullptr;
    return E_NOINTERFACE;
  }
  SMARTCG_FAKE_REFCOUNT
  HRESULT STDMETHODCALLTYPE Next(IDeckLink** device) override {
    if (next_ >= devices_.size()) {
      *device = nullptr;
      return S_FALSE;
    }
    *device = devices_[next_++];
    (*device)->AddRef();
    return S_OK;
  }

 private:
  std::vector<FakeDeckLink*> devices_;
  std::size_t next_ = 0;
};

inline DeckLinkSource fakeSource(std::vector<FakeDeckLink*> devices) {
  return {[devices](IDeckLinkIterator** iterator) {
    *iterator = new FakeIterator(devices);
    return S_OK;
  }};
}

}  // namespace smartcg::testing
