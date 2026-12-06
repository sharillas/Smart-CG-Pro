#include <doctest/doctest.h>
#include <smartcg/core/monitor_frame.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <vector>

using namespace smartcg;

namespace {
struct Zone {
  int w, h, images;
  std::vector<std::uint64_t> storage;  // alinhada a 8 bytes, como uma zona de memória partilhada
  Zone(int width, int height, int count) : w(width), h(height), images(count), storage(monitorBytes(width, height, count) / 8 + 1) { initMonitor(base(), w, h, images); }
  void* base() { return storage.data(); }
  std::size_t bytes() const { return monitorBytes(w, h, images); }
  void fill(int index, std::uint8_t value) {
    std::uint8_t* pixels = beginWrite(base(), index);
    std::memset(pixels, value, static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    endWrite(base(), index);
  }
};
}  // namespace

TEST_CASE("o que se escreve numa imagem lê-se igual, e as imagens não se misturam") {
  Zone z(16, 9, 2);
  std::vector<std::uint8_t> a(16 * 9 * 4), b(16 * 9 * 4);
  std::uint64_t fa = 0, fb = 0;
  CHECK_FALSE(readImage(z.base(), z.bytes(), 0, a.data(), &fa));   // ainda nada foi escrito
  z.fill(0, 0x11); z.fill(1, 0x22);
  REQUIRE(readImage(z.base(), z.bytes(), 0, a.data(), &fa)); REQUIRE(readImage(z.base(), z.bytes(), 1, b.data(), &fb));
  CHECK(a.front() == 0x11); CHECK(a.back() == 0x11); CHECK(b.front() == 0x22); CHECK(b.back() == 0x22);
  CHECK(fa == 1); CHECK(fb == 1);
  MonitorLayout layout;
  REQUIRE(monitorLayout(z.base(), z.bytes(), layout));
  CHECK(layout.width == 16); CHECK(layout.height == 9); CHECK(layout.images == 2);
}

TEST_CASE("só se copia quando há imagem nova") {
  Zone z(8, 8, 1);
  std::vector<std::uint8_t> pixels(8 * 8 * 4);
  std::uint64_t frame = 0;
  z.fill(0, 5);
  CHECK(readImage(z.base(), z.bytes(), 0, pixels.data(), &frame));
  CHECK_FALSE(readImage(z.base(), z.bytes(), 0, pixels.data(), &frame));
  z.fill(0, 6);
  CHECK(readImage(z.base(), z.bytes(), 0, pixels.data(), &frame));
  CHECK(pixels[0] == 6); CHECK(frame == 2);
}

TEST_CASE("uma imagem a meio de ser escrita não se lê, nem bloqueia quem lê") {
  Zone z(8, 8, 1);
  std::vector<std::uint8_t> pixels(8 * 8 * 4, 0xEE);
  std::uint64_t frame = 0;
  z.fill(0, 5);
  std::uint8_t* writing = beginWrite(z.base(), 0);   // o escritor parou aqui (ou morreu)
  writing[0] = 9;
  CHECK_FALSE(readImage(z.base(), z.bytes(), 0, pixels.data(), &frame));
  CHECK(pixels[0] == 0xEE); CHECK(frame == 0);
  endWrite(z.base(), 0);
  CHECK(readImage(z.base(), z.bytes(), 0, pixels.data(), &frame));
}

TEST_CASE("uma zona que não é dos monitores, ou mais pequena do que diz, é recusada") {
  Zone z(8, 8, 2);
  std::vector<std::uint8_t> pixels(8 * 8 * 4);
  std::uint64_t frame = 0;
  z.fill(0, 5);
  MonitorLayout layout;
  CHECK_FALSE(monitorLayout(z.base(), z.bytes() - 1, layout));
  CHECK_FALSE(monitorLayout(z.base(), 10, layout));
  CHECK_FALSE(monitorLayout(nullptr, 1000, layout));
  CHECK_FALSE(readImage(z.base(), z.bytes() - 1, 0, pixels.data(), &frame));
  CHECK_FALSE(readImage(z.base(), z.bytes(), 2, pixels.data(), &frame));
  CHECK_FALSE(readImage(z.base(), z.bytes(), -1, pixels.data(), &frame));
  std::uint32_t wrong = 0x12345678;
  std::memcpy(z.base(), &wrong, 4);
  CHECK_FALSE(readImage(z.base(), z.bytes(), 0, pixels.data(), &frame));
  // Um cabeçalho com medidas absurdas não leva o leitor a ler fora da zona.
  Zone y(8, 8, 1);
  std::uint32_t huge = 100000;
  std::memcpy(static_cast<std::uint8_t*>(y.base()) + 8, &huge, 4);
  CHECK_FALSE(readImage(y.base(), y.bytes(), 0, pixels.data(), &frame));
  CHECK(monitorBytes(0, 8, 1) == 0); CHECK(monitorBytes(8, 8, 0) == 0); CHECK(monitorBytes(8, 8, 99) == 0);
}

TEST_CASE("com um fio a escrever muito mais depressa do que o motor, quem lê nunca vê uma imagem a meio") {
  Zone z(320, 180, 1);
  std::atomic<bool> stop{false};
  std::thread writer([&] {
    for (std::uint8_t value = 1; !stop.load(); value = static_cast<std::uint8_t>(value % 250 + 1)) {
      z.fill(0, value);
      // Uma folga curta entre imagens, como há entre frames: sem ela quem lê pode nunca apanhar uma inteira.
      const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(150);
      while (std::chrono::steady_clock::now() < until) std::this_thread::yield();
    }
  });
  std::vector<std::uint8_t> pixels(320 * 180 * 4);
  std::uint64_t frame = 0;
  int read = 0, torn = 0;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (read < 500 && std::chrono::steady_clock::now() < deadline) {
    if (!readImage(z.base(), z.bytes(), 0, pixels.data(), &frame)) continue;
    read++;
    for (std::uint8_t p : pixels) if (p != pixels[0]) { torn++; break; }
  }
  stop = true;
  writer.join();
  CHECK(read > 0); CHECK(torn == 0);
}
