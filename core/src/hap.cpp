#include <smartcg/core/hap.h>
#include <smartcg/core/snappy.h>

#include <algorithm>
#include <cstring>

namespace smartcg {

namespace {

struct Section {
  std::uint8_t type = 0;
  const std::uint8_t* data = nullptr;  // o conteúdo, depois do cabeçalho
  std::size_t size = 0;                // o tamanho do conteúdo
  std::size_t total = 0;               // cabeçalho mais conteúdo
};

Section readSection(const std::uint8_t* p, std::size_t n) {
  if (n < 4) throw MediaError("o frame HAP está cortado");
  Section s;
  s.type = p[3];
  std::size_t header = 4;
  std::size_t size = static_cast<std::size_t>(p[0]) | (static_cast<std::size_t>(p[1]) << 8) | (static_cast<std::size_t>(p[2]) << 16);
  if (size == 0) {  // cabeçalho comprido: o tamanho vem nos 4 bytes seguintes
    if (n < 8) throw MediaError("o frame HAP está cortado");
    size = static_cast<std::size_t>(p[4]) | (static_cast<std::size_t>(p[5]) << 8) | (static_cast<std::size_t>(p[6]) << 16) | (static_cast<std::size_t>(p[7]) << 24);
    header = 8;
  }
  if (size > n - header) throw MediaError("o frame HAP está cortado");
  s.data = p + header;
  s.size = size;
  s.total = header + size;
  return s;
}

std::uint32_t le32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) | (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

// Um bloco de dados: sem compressão (0x0A) ou com Snappy (0x0B). `out` é onde escrever, com `room` bytes.
// Devolve quantos escreveu.
std::size_t unpackBlock(std::uint8_t compressor, const std::uint8_t* in, std::size_t size, std::uint8_t* out, std::size_t room) {
  if (compressor == 0x0A) {
    if (size > room) throw MediaError("o frame HAP tem dados a mais");
    std::memcpy(out, in, size);
    return size;
  }
  if (compressor == 0x0B) {
    const std::size_t n = snappyLength(in, size);
    if (n > room) throw MediaError("o frame HAP tem dados a mais");
    snappyUncompress(in, size, out, n);
    return n;
  }
  throw MediaError("o frame HAP usa um compressor que não existe");
}

}  // namespace

void decodeHapFrame(const std::uint8_t* data, std::size_t size, int width, int height, VideoFrame& out) {
  if (width <= 0 || height <= 0) throw MediaError("o frame HAP não tem tamanho");
  const Section top = readSection(data, size);
  if (top.total != size) throw MediaError("este frame HAP tem duas texturas (HAP Q Alpha), que não se tocam: converte-o para HAP Alpha");
  const std::uint8_t compressor = top.type >> 4, texture = top.type & 0x0F;
  if (compressor == 0x0D) throw MediaError("este frame HAP tem várias texturas (HAP Q Alpha), que não se tocam: converte-o para HAP Alpha");

  PixelFormat format;
  switch (texture) {
    case 0x0B: format = PixelFormat::Dxt1; break;
    case 0x0E: format = PixelFormat::Dxt5; break;
    case 0x0F: format = PixelFormat::YcocgDxt5; break;
    case 0x01: throw MediaError("este frame HAP só tem alfa (RGTC1), que não se toca");
    case 0x0C: throw MediaError("este frame é HAP R (BC7), que não se toca: converte-o para HAP Alpha");
    default: throw MediaError("este frame HAP tem uma textura que não conheço");
  }

  const int codedWidth = (width + 3) & ~3, codedHeight = (height + 3) & ~3;
  const std::size_t expected = frameBytes(format, codedWidth, codedHeight);
  out.format = format;
  out.width = width;
  out.height = height;
  out.codedWidth = codedWidth;
  out.codedHeight = codedHeight;
  out.straightAlpha = true;
  out.data.assign(expected, 0);

  if (compressor == 0x0A || compressor == 0x0B) {
    const std::size_t written = unpackBlock(static_cast<std::uint8_t>(compressor), top.data, top.size, out.data.data(), expected);
    if (written != expected) throw MediaError("o frame HAP tem menos dados do que o tamanho pede");
    return;
  }
  if (compressor != 0x0C) throw MediaError("o frame HAP usa um compressor que não existe");

  // Em blocos: uma secção com as instruções (compressor, tamanho e, talvez, posição de cada bloco), e os blocos a seguir.
  const Section container = readSection(top.data, top.size);
  if (container.type != 0x01) throw MediaError("o frame HAP em blocos não tem as instruções de descodificação");
  const std::uint8_t* compressors = nullptr;
  const std::uint8_t* sizes = nullptr;
  const std::uint8_t* offsets = nullptr;
  std::size_t chunks = 0, sizesBytes = 0, offsetsBytes = 0;
  for (std::size_t pos = 0; pos < container.size;) {
    const Section inner = readSection(container.data + pos, container.size - pos);
    if (inner.type == 0x02) { compressors = inner.data; chunks = inner.size; }
    else if (inner.type == 0x03) { sizes = inner.data; sizesBytes = inner.size; }
    else if (inner.type == 0x04) { offsets = inner.data; offsetsBytes = inner.size; }
    pos += inner.total;
  }
  if (!compressors || !sizes || chunks == 0 || sizesBytes != chunks * 4) throw MediaError("as instruções do frame HAP estão incompletas");
  if (offsets && offsetsBytes != chunks * 4) throw MediaError("as instruções do frame HAP estão incompletas");

  std::size_t source = container.total, sequential = 0, filled = 0;
  for (std::size_t i = 0; i < chunks; i++) {
    const std::size_t chunkSize = le32(sizes + i * 4);
    if (chunkSize > top.size - source) throw MediaError("o frame HAP está cortado num bloco");
    const std::size_t destination = offsets ? le32(offsets + i * 4) : sequential;
    if (destination > expected) throw MediaError("o frame HAP tem um bloco fora do sítio");
    const std::size_t n = unpackBlock(compressors[i], top.data + source, chunkSize, out.data.data() + destination, expected - destination);
    sequential = destination + n;
    filled += n;
    source += chunkSize;
  }
  if (filled != expected) throw MediaError("o frame HAP tem menos dados do que o tamanho pede");
}

}  // namespace smartcg
