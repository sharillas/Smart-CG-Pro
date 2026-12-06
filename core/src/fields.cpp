#include <smartcg/core/fields.h>

#include <algorithm>
#include <cstring>

namespace smartcg {

void copyRows(std::uint8_t* dst, std::size_t dstStride, const std::uint8_t* src, std::size_t srcStride, std::size_t bytesPerRow,
              int height, int field) {
  const int first = field == 1 ? 1 : 0;
  const int step = field < 0 ? 1 : 2;
  for (int y = first; y < height; y += step) {
    const auto row = static_cast<std::size_t>(y);
    std::memcpy(dst + row * dstStride, src + row * srcStride, bytesPerRow);
  }
}

std::int64_t nextScheduleIndex(std::int64_t next, std::int64_t streamTime, std::int64_t frameDuration) {
  if (frameDuration <= 0 || streamTime < 0) return next;
  return std::max(next, streamTime / frameDuration + 1);
}

}  // namespace smartcg
