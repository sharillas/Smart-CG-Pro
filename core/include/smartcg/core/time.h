#pragma once

namespace smartcg {

// Cadência de vídeo como fração exata (59,94 = 60000/1001).
struct FrameRate {
  int num;
  int den;
  constexpr double fps() const { return static_cast<double>(num) / den; }
  constexpr double frameDuration() const { return static_cast<double>(den) / num; }
};

inline constexpr FrameRate kRate25{25, 1}, kRate50{50, 1}, kRate2997{30000, 1001}, kRate5994{60000, 1001}, kRate60{60, 1};

}  // namespace smartcg
