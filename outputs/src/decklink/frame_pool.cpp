#include "frame_pool.h"

#include <stdexcept>
#include <string>

namespace smartcg {
namespace {

using Microsoft::WRL::ComPtr;

// Um buffer de vídeo sobre memória reservada diretamente ao Windows. Liberta-se quando a última referência sai.
class PinnedBuffer final : public IDeckLinkVideoBuffer {
 public:
  explicit PinnedBuffer(std::size_t size) : size_(size) {
    memory_ = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!memory_) throw std::runtime_error("sem memória para os frames da saída SDI");
    locked_ = VirtualLock(memory_, size) != 0;
  }
  virtual ~PinnedBuffer() {
    if (locked_) VirtualUnlock(memory_, size_);
    VirtualFree(memory_, 0, MEM_RELEASE);
  }

  std::uint8_t* memory() const { return memory_; }
  bool locked() const { return locked_; }

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    if (!out) return E_POINTER;
    if (iid == IID_IUnknown || iid == IID_IDeckLinkVideoBuffer) {
      *out = static_cast<IDeckLinkVideoBuffer*>(this);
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
  HRESULT STDMETHODCALLTYPE GetBytes(void** buffer) override {
    if (!buffer) return E_POINTER;
    *buffer = memory_;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetSize(ULONGLONG* size) override {
    if (!size) return E_POINTER;
    *size = size_;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE StartAccess(BMDBufferAccessFlags) override { return S_OK; }
  HRESULT STDMETHODCALLTYPE EndAccess(BMDBufferAccessFlags) override { return S_OK; }

 private:
  std::atomic<ULONG> refs_{1};
  std::size_t size_;
  std::uint8_t* memory_ = nullptr;
  bool locked_ = false;
};

// Deixa o processo fixar mais `bytes` de memória: por omissão o Windows só permite umas centenas de KB.
void allowLocking(std::size_t bytes) {
  SIZE_T minimum = 0, maximum = 0;
  const HANDLE process = GetCurrentProcess();
  if (!GetProcessWorkingSetSize(process, &minimum, &maximum)) return;
  const SIZE_T margin = 8u * 1024 * 1024;
  const SIZE_T wantedMinimum = minimum + bytes + margin;
  const SIZE_T wantedMaximum = maximum > wantedMinimum + margin ? maximum : wantedMinimum + margin;
  SetProcessWorkingSetSize(process, wantedMinimum, wantedMaximum);  // se falhar, os buffers ficam por fixar
}

}  // namespace

FramePool::FramePool(IDeckLinkOutput* output, int width, int height, int count) : entries_(static_cast<std::size_t>(count < 1 ? 1 : count)) {
  if (!output || width < 1 || height < 1) throw std::runtime_error("pool de frames com tamanho inválido");
  int rowBytes = 0;
  if (FAILED(output->RowBytesForPixelFormat(bmdFormat8BitBGRA, width, &rowBytes)) || rowBytes < width * 4)
    throw std::runtime_error("a placa não deu o tamanho de linha para BGRA de 8 bits");
  stride_ = static_cast<std::size_t>(rowBytes);
  const std::size_t size = stride_ * static_cast<std::size_t>(height);

  allowLocking(size * entries_.size());
  for (Entry& entry : entries_) {
    ComPtr<PinnedBuffer> buffer;
    buffer.Attach(new PinnedBuffer(size));
    pinned_ = pinned_ && buffer->locked();
    if (FAILED(output->CreateVideoFrameWithBuffer(width, height, rowBytes, bmdFormat8BitBGRA, bmdFrameFlagDefault, buffer.Get(), &entry.frame)) ||
        !entry.frame)
      throw std::runtime_error("a placa não criou os frames de saída");
    entry.bytes = buffer->memory();  // o frame segura o buffer; a memória vive enquanto o frame viver
  }
}

FramePool::~FramePool() = default;

bool FramePool::acquire(Slot& slot) {
  for (Entry& entry : entries_) {
    bool expected = true;
    if (entry.free.compare_exchange_strong(expected, false)) {
      slot.frame = entry.frame.Get();
      slot.bytes = entry.bytes;
      return true;
    }
  }
  return false;
}

void FramePool::release(IDeckLinkVideoFrame* frame) {
  for (Entry& entry : entries_)
    if (static_cast<IDeckLinkVideoFrame*>(entry.frame.Get()) == frame) {
      entry.free = true;
      return;
    }
}

}  // namespace smartcg
