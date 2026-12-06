#pragma once

#include <cstdint>

namespace smartcg {

// Código de saída do motor quando o render deixa de produzir frames: a guarda relança-o.
inline constexpr int kExitStalled = 4;

// Dá sinal quando o contador de frames deixa de avançar durante `limitSeconds`.
class StallDetector {
 public:
  explicit StallDetector(double limitSeconds = 2.0) : limit_(limitSeconds) {}

  // Chamar de vez em quando com o total de frames entregues e a hora. true = o render está parado.
  bool stalled(std::uint64_t framesDelivered, double nowSeconds) {
    if (!started_ || framesDelivered != lastFrames_) {
      started_ = true;
      lastFrames_ = framesDelivered;
      lastChange_ = nowSeconds;
      return false;
    }
    return nowSeconds - lastChange_ >= limit_;
  }

 private:
  double limit_;
  bool started_ = false;
  std::uint64_t lastFrames_ = 0;
  double lastChange_ = 0;
};

}  // namespace smartcg
