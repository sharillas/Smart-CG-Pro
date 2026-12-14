#include <doctest/doctest.h>

#include <smartcg/core/hap.h>
#include <smartcg/core/mov.h>
#include <smartcg/core/snappy.h>

#include <cstdint>
#include <filesystem>
#include <vector>

using namespace smartcg;

namespace {
const std::filesystem::path data = std::filesystem::path(TESTDATA_DIR);

// Um cabeçalho de secção HAP: 3 bytes de tamanho, 1 de tipo.
std::vector<std::uint8_t> section(std::uint8_t type, const std::vector<std::uint8_t>& payload, bool extended = false) {
  std::vector<std::uint8_t> v;
  const std::uint32_t n = static_cast<std::uint32_t>(payload.size());
  if (extended) {
    v = {0, 0, 0, type, static_cast<std::uint8_t>(n), static_cast<std::uint8_t>(n >> 8), static_cast<std::uint8_t>(n >> 16), static_cast<std::uint8_t>(n >> 24)};
  } else {
    v = {static_cast<std::uint8_t>(n), static_cast<std::uint8_t>(n >> 8), static_cast<std::uint8_t>(n >> 16), type};
  }
  v.insert(v.end(), payload.begin(), payload.end());
  return v;
}

std::vector<std::uint8_t> blocks(int count, std::uint8_t seed) {  // 8 bytes por bloco DXT1
  std::vector<std::uint8_t> v;
  for (int i = 0; i < count * 8; i++) v.push_back(static_cast<std::uint8_t>(seed + i));
  return v;
}

bool fails(const std::vector<std::uint8_t>& frame, int w = 8, int h = 4) {
  VideoFrame out;
  try { decodeHapFrame(frame.data(), frame.size(), w, h, out); } catch (const MediaError&) { return true; }
  return false;
}
}  // namespace

TEST_CASE("hap: um frame DXT1 sem compressão") {
  const auto payload = blocks(2, 7);  // 8x4 são dois blocos
  const auto frame = section(0xAB, payload);
  VideoFrame v;
  decodeHapFrame(frame.data(), frame.size(), 8, 4, v);
  CHECK(v.format == PixelFormat::Dxt1); CHECK(v.width == 8); CHECK(v.height == 4);
  CHECK(v.codedWidth == 8); CHECK(v.codedHeight == 4);
  CHECK(v.data == payload);
}

TEST_CASE("hap: o tamanho a mostrar não precisa de ser múltiplo de 4") {
  const auto frame = section(0xAB, blocks(2, 1));  // 2 blocos: dados de 8x4
  VideoFrame v;
  decodeHapFrame(frame.data(), frame.size(), 6, 3, v);
  CHECK(v.width == 6); CHECK(v.height == 3); CHECK(v.codedWidth == 8); CHECK(v.codedHeight == 4);
}

TEST_CASE("hap: cabeçalho de 8 bytes, Snappy e os tipos de textura") {
  const auto payload = blocks(2, 3);
  // Snappy: o fluxo é "literal de 16 bytes": tamanho 16, tag (15<<2)
  std::vector<std::uint8_t> packed{16, static_cast<std::uint8_t>(15 << 2)};
  packed.insert(packed.end(), payload.begin(), payload.end());
  VideoFrame v;
  const auto a = section(0xBB, packed, true);
  decodeHapFrame(a.data(), a.size(), 8, 4, v);
  CHECK(v.format == PixelFormat::Dxt1); CHECK(v.data == payload);

  const auto alpha = section(0xAE, std::vector<std::uint8_t>(32, 9));  // DXT5: 16 bytes por bloco
  decodeHapFrame(alpha.data(), alpha.size(), 8, 4, v);
  CHECK(v.format == PixelFormat::Dxt5); CHECK(v.straightAlpha); CHECK(v.data.size() == 32);

  const auto q = section(0xAF, std::vector<std::uint8_t>(32, 9));
  decodeHapFrame(q.data(), q.size(), 8, 4, v);
  CHECK(v.format == PixelFormat::YcocgDxt5);
}

TEST_CASE("hap: em blocos, cada um com o seu compressor") {
  const auto first = blocks(1, 10), second = blocks(1, 50);
  std::vector<std::uint8_t> packedFirst{8, static_cast<std::uint8_t>(7 << 2)};
  packedFirst.insert(packedFirst.end(), first.begin(), first.end());
  const std::uint32_t s1 = static_cast<std::uint32_t>(packedFirst.size()), s2 = static_cast<std::uint32_t>(second.size());
  const auto compressors = section(0x02, {0x0B, 0x0A});
  const auto sizes = section(0x03, {static_cast<std::uint8_t>(s1), 0, 0, 0, static_cast<std::uint8_t>(s2), 0, 0, 0});
  std::vector<std::uint8_t> container = compressors;
  container.insert(container.end(), sizes.begin(), sizes.end());
  std::vector<std::uint8_t> body = section(0x01, container);
  body.insert(body.end(), packedFirst.begin(), packedFirst.end());
  body.insert(body.end(), second.begin(), second.end());
  const auto frame = section(0xCB, body);
  VideoFrame v;
  decodeHapFrame(frame.data(), frame.size(), 8, 4, v);
  std::vector<std::uint8_t> expected = first;
  expected.insert(expected.end(), second.begin(), second.end());
  CHECK(v.format == PixelFormat::Dxt1); CHECK(v.data == expected);
}

TEST_CASE("hap: recusa o que está estragado ou não se toca") {
  CHECK(fails({}));
  CHECK(fails(section(0xAB, blocks(1, 0))));                       // poucos dados para 8x4
  CHECK(fails(section(0xAB, blocks(3, 0))));                       // dados a mais
  CHECK(fails(section(0xA1, blocks(1, 0))));                       // só alfa (RGTC1)
  CHECK(fails(section(0xAC, blocks(2, 0))));                       // HAP R (BC7)
  CHECK(fails(section(0xDB, blocks(2, 0))));                       // compressor que não existe
  auto cut = section(0xAB, blocks(2, 0));
  cut.resize(cut.size() - 3);
  CHECK(fails(cut));                                               // o cabeçalho diz mais do que há
  auto two = section(0xAB, blocks(2, 0));                          // HAP Q Alpha: duas texturas no mesmo frame
  const auto extra = section(0xAE, std::vector<std::uint8_t>(32, 0));
  two.insert(two.end(), extra.begin(), extra.end());
  CHECK(fails(two));
}

TEST_CASE("mov: lê um HAP verdadeiro, frame a frame") {
  const MovVideo mov = MovVideo::open(data / "hap_dxt1.mov");
  CHECK(mov.codec() == "Hap1"); CHECK(mov.width() == 16); CHECK(mov.height() == 16);
  CHECK(mov.frameCount() == 4); CHECK(mov.fps() == doctest::Approx(25));
  const auto first = mov.readSample(0), third = mov.readSample(2);
  VideoFrame a, b;
  decodeHapFrame(first.data(), first.size(), mov.width(), mov.height(), a);
  decodeHapFrame(third.data(), third.size(), mov.width(), mov.height(), b);
  REQUIRE(a.data.size() == 4 * 4 * 8);
  // Os dois primeiros frames são vermelhos e os seguintes verdes (RGB565 nos dois primeiros bytes de cada bloco)
  CHECK(a.data[0] == 0x00); CHECK(a.data[1] == 0xF8);
  CHECK(b.data[0] == 0xE0); CHECK(b.data[1] == 0x07);
  CHECK_THROWS_AS(mov.readSample(4), MediaError);
  CHECK_THROWS_AS(mov.readSample(-1), MediaError);
}

TEST_CASE("mov: HAP Alpha com Snappy traz o alfa") {
  const MovVideo mov = MovVideo::open(data / "hap_alpha_snappy.mov");
  CHECK(mov.codec() == "Hap5"); CHECK(mov.frameCount() == 4);
  VideoFrame opaque, clear;
  const auto s0 = mov.readSample(0), s3 = mov.readSample(3);
  decodeHapFrame(s0.data(), s0.size(), mov.width(), mov.height(), opaque);
  decodeHapFrame(s3.data(), s3.size(), mov.width(), mov.height(), clear);
  CHECK(opaque.format == PixelFormat::Dxt5); CHECK(opaque.straightAlpha);
  CHECK(opaque.data.size() == 4 * 4 * 16);
  CHECK(opaque.data[0] == 255);  // o primeiro byte de cada bloco é o alfa mais alto
  CHECK(clear.data[0] == 0); CHECK(clear.data[1] == 0);
}

TEST_CASE("mov: HAP Q em blocos descodifica como em bloco único") {
  const MovVideo chunked = MovVideo::open(data / "hap_q_chunks.mov"), single = MovVideo::open(data / "hap_q_single.mov");
  CHECK(chunked.codec() == "HapY"); REQUIRE(chunked.frameCount() == single.frameCount());
  for (std::int64_t i = 0; i < single.frameCount(); i++) {
    const auto c = chunked.readSample(i), s = single.readSample(i);
    VideoFrame a, b;
    decodeHapFrame(c.data(), c.size(), 32, 32, a);
    decodeHapFrame(s.data(), s.size(), 32, 32, b);
    CHECK(a.format == PixelFormat::YcocgDxt5);
    CHECK(a.data == b.data);
  }
}

TEST_CASE("mov: ficheiros que não são MOV") {
  CHECK_THROWS_AS(MovVideo::open(data / "nao-existe.mov"), MediaError);
  CHECK_THROWS_AS(MovVideo::open(data / "hap_dxt1.mov.nada"), MediaError);
}
