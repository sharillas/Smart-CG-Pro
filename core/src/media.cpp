#include <smartcg/core/media.h>

namespace smartcg {

std::size_t frameBytes(PixelFormat format, int codedWidth, int codedHeight) {
  if (codedWidth <= 0 || codedHeight <= 0) return 0;
  const std::size_t w = static_cast<std::size_t>(codedWidth), h = static_cast<std::size_t>(codedHeight);
  switch (format) {
    case PixelFormat::Bgra8:
      return w * h * 4;
    case PixelFormat::Dxt1:
      return (w / 4) * (h / 4) * 8;
    case PixelFormat::Dxt5:
    case PixelFormat::YcocgDxt5:
      return (w / 4) * (h / 4) * 16;
  }
  return 0;
}

}  // namespace smartcg
