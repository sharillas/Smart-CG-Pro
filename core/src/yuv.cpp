#include <smartcg/core/yuv.h>

#include <algorithm>

namespace smartcg {
namespace {

inline std::uint8_t clamp8(int v) { return static_cast<std::uint8_t>(v < 0 ? 0 : v > 255 ? 255 : v); }

}  // namespace

int inputStep(int sourceWidth, int maxWidth) {
  if (sourceWidth <= 0 || maxWidth <= 0) return 1;
  int step = 1;
  while ((sourceWidth + step - 1) / step > maxWidth) step++;
  return step;
}

void uyvyToBgra(const std::uint8_t* src, int rowBytes, int sourceWidth, int sourceHeight, int step, bool rec709, std::uint8_t* dst) {
  step = std::max(1, step);
  const int outWidth = sourceWidth / step, outHeight = sourceHeight / step;
  // Coeficientes em 1/256: Y (298), Cr→R, Cb→G, Cr→G, Cb→B.
  const int crR = rec709 ? 459 : 409, cbG = rec709 ? 55 : 100, crG = rec709 ? 136 : 208, cbB = rec709 ? 541 : 516;
  for (int y = 0; y < outHeight; y++) {
    const std::uint8_t* row = src + static_cast<std::size_t>(y) * static_cast<std::size_t>(step) * static_cast<std::size_t>(rowBytes);
    std::uint8_t* out = dst + static_cast<std::size_t>(y) * static_cast<std::size_t>(outWidth) * 4;
    for (int x = 0; x < outWidth; x++) {
      const int sx = x * step;
      const std::uint8_t* pair = row + static_cast<std::size_t>(sx / 2) * 4;  // Cb Y0 Cr Y1
      const int luma = (sx & 1) ? pair[3] : pair[1];
      const int cb = pair[0] - 128, cr = pair[2] - 128;
      const int c = 298 * std::max(0, luma - 16);
      out[0] = clamp8((c + cbB * cb + 128) >> 8);
      out[1] = clamp8((c - cbG * cb - crG * cr + 128) >> 8);
      out[2] = clamp8((c + crR * cr + 128) >> 8);
      out[3] = 255;
      out += 4;
    }
  }
}

}  // namespace smartcg
