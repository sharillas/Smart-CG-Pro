#include <smartcg/core/tga.h>

#include <cstring>
#include <string>

namespace smartcg {

VideoFrame decodeTga(const std::uint8_t* data, std::size_t size) {
  if (size < 18) throw MediaError("o ficheiro TGA está cortado");
  const int idLength = data[0], colorMapType = data[1], imageType = data[2];
  const int width = data[12] | (data[13] << 8), height = data[14] | (data[15] << 8);
  const int bits = data[16], descriptor = data[17];
  if (colorMapType != 0 || (imageType != 2 && imageType != 3 && imageType != 10 && imageType != 11))
    throw MediaError("este TGA tem paleta ou um tipo que não leio (só cor verdadeira e cinzento)");
  if (width <= 0 || height <= 0) throw MediaError("o TGA não tem tamanho");
  const bool gray = imageType == 3 || imageType == 11;
  const bool rle = imageType >= 10;
  if (gray ? bits != 8 : (bits != 24 && bits != 32)) throw MediaError("este TGA tem " + std::to_string(bits) + " bits por píxel, que não leio");
  const std::size_t bytesPerPixel = static_cast<std::size_t>(bits) / 8;
  const std::size_t pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  std::size_t pos = 18 + static_cast<std::size_t>(idLength);
  if (pos > size) throw MediaError("o ficheiro TGA está cortado");

  // Primeiro os píxeis tal como estão no ficheiro (já em BGRA), depois vira-se se a origem for em baixo.
  std::vector<std::uint8_t> raw(pixels * 4);
  const auto put = [&](std::size_t index, const std::uint8_t* src) {
    std::uint8_t* dst = &raw[index * 4];
    if (gray) { dst[0] = dst[1] = dst[2] = src[0]; dst[3] = 255; }
    else { dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = bytesPerPixel == 4 ? src[3] : 255; }
  };
  if (!rle) {
    if (pixels * bytesPerPixel > size - pos) throw MediaError("o ficheiro TGA está cortado");
    for (std::size_t i = 0; i < pixels; i++) put(i, data + pos + i * bytesPerPixel);
  } else {
    std::size_t done = 0;
    while (done < pixels) {
      if (pos >= size) throw MediaError("o ficheiro TGA está cortado");
      const std::uint8_t packet = data[pos++];
      const std::size_t count = static_cast<std::size_t>(packet & 0x7F) + 1;
      if (done + count > pixels) throw MediaError("o TGA tem píxeis a mais");
      if (packet & 0x80) {
        if (bytesPerPixel > size - pos) throw MediaError("o ficheiro TGA está cortado");
        for (std::size_t i = 0; i < count; i++) put(done + i, data + pos);
        pos += bytesPerPixel;
      } else {
        if (count * bytesPerPixel > size - pos) throw MediaError("o ficheiro TGA está cortado");
        for (std::size_t i = 0; i < count; i++) put(done + i, data + pos + i * bytesPerPixel);
        pos += count * bytesPerPixel;
      }
      done += count;
    }
  }

  VideoFrame frame;
  frame.format = PixelFormat::Bgra8;
  frame.width = frame.codedWidth = width;
  frame.height = frame.codedHeight = height;
  frame.straightAlpha = true;
  const bool topFirst = (descriptor & 0x20) != 0;
  const bool rightFirst = (descriptor & 0x10) != 0;
  frame.data.resize(raw.size());
  for (int y = 0; y < height; y++) {
    const int sourceRow = topFirst ? y : height - 1 - y;
    for (int x = 0; x < width; x++) {
      const int sourceColumn = rightFirst ? width - 1 - x : x;
      std::memcpy(&frame.data[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4],
                  &raw[(static_cast<std::size_t>(sourceRow) * static_cast<std::size_t>(width) + static_cast<std::size_t>(sourceColumn)) * 4], 4);
    }
  }
  return frame;
}

}  // namespace smartcg
