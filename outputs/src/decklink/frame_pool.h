#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "decklink_api.h"

namespace smartcg {

// Os frames de uma saída DeckLink, criados uma vez ao abrir: cada um sobre um buffer próprio em memória
// fixada (não paginável, quando o Windows o permite), para as transferências serem rápidas e previsíveis.
// Pedir e devolver um frame não aloca memória e pode fazer-se de qualquer fio.
// Os buffers têm contagem de referências: se a placa ainda segurar um frame quando o pool desaparece,
// a memória desse frame só é libertada quando a placa o largar.
class FramePool {
 public:
  struct Slot {
    IDeckLinkMutableVideoFrame* frame = nullptr;
    std::uint8_t* bytes = nullptr;  // `stride()` bytes por linha
  };

  // Lança std::runtime_error se a placa não criar os frames ou faltar memória.
  FramePool(IDeckLinkOutput* output, int width, int height, int count);
  ~FramePool();
  FramePool(const FramePool&) = delete;
  FramePool& operator=(const FramePool&) = delete;

  bool acquire(Slot& slot);                   // false se não houver nenhum livre
  void release(IDeckLinkVideoFrame* frame);   // um frame que não é deste pool é ignorado

  std::size_t stride() const { return stride_; }
  int count() const { return static_cast<int>(entries_.size()); }
  bool pinned() const { return pinned_; }     // false se o Windows não deixou fixar a memória (funciona na mesma)

 private:
  struct Entry {
    Microsoft::WRL::ComPtr<IDeckLinkMutableVideoFrame> frame;
    std::uint8_t* bytes = nullptr;
    std::atomic<bool> free{true};
  };
  std::vector<Entry> entries_;
  std::size_t stride_ = 0;
  bool pinned_ = true;
};

}  // namespace smartcg
