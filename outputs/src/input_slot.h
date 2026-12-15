#pragma once

#include <smartcg/outputs/sdi_input.h>

#include <mutex>

namespace smartcg {

// A passagem do último frame de um fio (o da placa) para outro (o do render). O frame faz-se fora do
// cadeado, num buffer de trás; só a troca é que o toma.
class InputSlot {
 public:
  // `fill` recebe um buffer de largura × altura × 4 bytes e escreve lá o frame.
  template <class Fill>
  void publish(int width, int height, Fill&& fill) {
    if (width <= 0 || height <= 0) return;
    back_.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    fill(back_.data());
    const std::lock_guard lock(mutex_);
    front_.swap(back_);
    width_ = width;
    height_ = height;
    ++sequence_;
  }

  bool copyLatest(SdiInputFrame& out, std::uint64_t after) const {
    const std::lock_guard lock(mutex_);
    if (sequence_ == 0 || sequence_ <= after) return false;
    out.width = width_;
    out.height = height_;
    out.sequence = sequence_;
    out.bgra = front_;
    return true;
  }

  std::uint64_t sequence() const {
    const std::lock_guard lock(mutex_);
    return sequence_;
  }

 private:
  mutable std::mutex mutex_;
  std::vector<std::uint8_t> front_, back_;
  int width_ = 0, height_ = 0;
  std::uint64_t sequence_ = 0;
};

}  // namespace smartcg
