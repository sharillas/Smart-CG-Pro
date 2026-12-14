#include <smartcg/core/snappy.h>

#include <cstring>

namespace smartcg {

namespace {

constexpr std::size_t kMaxLength = std::size_t{1} << 30;  // um frame de vídeo nunca chega a 1 GB

// O tamanho está no início, em "varint" (7 bits por byte).
std::size_t readLength(const std::uint8_t* in, std::size_t size, std::size_t& used) {
  std::uint64_t value = 0;
  for (std::size_t i = 0; i < size && i < 5; i++) {
    value |= static_cast<std::uint64_t>(in[i] & 0x7F) << (7 * i);
    if ((in[i] & 0x80) == 0) {
      used = i + 1;
      if (value > kMaxLength) throw MediaError("o Snappy diz que o resultado é grande demais");
      return static_cast<std::size_t>(value);
    }
  }
  throw MediaError("o Snappy está cortado no início");
}

}  // namespace

std::size_t snappyLength(const std::uint8_t* in, std::size_t size) {
  std::size_t used = 0;
  return readLength(in, size, used);
}

void snappyUncompress(const std::uint8_t* in, std::size_t size, std::uint8_t* out, std::size_t outSize) {
  std::size_t pos = 0;
  const std::size_t length = readLength(in, size, pos);
  if (length != outSize) throw MediaError("o Snappy tem um tamanho diferente do esperado");
  std::size_t written = 0;
  while (pos < size) {
    const std::uint8_t tag = in[pos++];
    const int kind = tag & 3;
    std::size_t copyLength = 0, offset = 0;
    if (kind == 0) {  // literal
      std::size_t n = tag >> 2;
      if (n >= 60) {
        const std::size_t extra = n - 59;  // 1 a 4 bytes com o tamanho
        if (pos + extra > size) throw MediaError("o Snappy está cortado num literal");
        n = 0;
        for (std::size_t i = 0; i < extra; i++) n |= static_cast<std::size_t>(in[pos + i]) << (8 * i);
        pos += extra;
      }
      n += 1;
      if (n > size - pos) throw MediaError("o Snappy está cortado num literal");
      if (n > outSize - written) throw MediaError("o Snappy escreve mais do que anunciou");
      std::memcpy(out + written, in + pos, n);
      pos += n;
      written += n;
      continue;
    }
    if (kind == 1) {
      if (pos + 1 > size) throw MediaError("o Snappy está cortado numa cópia");
      copyLength = 4 + ((tag >> 2) & 7);
      offset = (static_cast<std::size_t>(tag >> 5) << 8) | in[pos];
      pos += 1;
    } else if (kind == 2) {
      if (pos + 2 > size) throw MediaError("o Snappy está cortado numa cópia");
      copyLength = 1 + (tag >> 2);
      offset = in[pos] | (static_cast<std::size_t>(in[pos + 1]) << 8);
      pos += 2;
    } else {
      if (pos + 4 > size) throw MediaError("o Snappy está cortado numa cópia");
      copyLength = 1 + (tag >> 2);
      offset = in[pos] | (static_cast<std::size_t>(in[pos + 1]) << 8) | (static_cast<std::size_t>(in[pos + 2]) << 16) |
               (static_cast<std::size_t>(in[pos + 3]) << 24);
      pos += 4;
    }
    if (offset == 0 || offset > written) throw MediaError("o Snappy copia de um sítio que ainda não escreveu");
    if (copyLength > outSize - written) throw MediaError("o Snappy escreve mais do que anunciou");
    for (std::size_t i = 0; i < copyLength; i++, written++) out[written] = out[written - offset];  // byte a byte: a cópia pode sobrepor-se
  }
  if (written != outSize) throw MediaError("o Snappy acabou antes do tamanho anunciado");
}

}  // namespace smartcg
