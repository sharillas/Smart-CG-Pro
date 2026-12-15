#include <doctest/doctest.h>

#include "temp_dir.h"

#include <smartcg/core/video_source.h>

#include <cstdint>
#include <fstream>
#include <vector>

using namespace smartcg;
namespace fs = std::filesystem;

namespace {
void writeTga(const fs::path& file, std::uint8_t blue) {  // 2x1, 24 bits, origem em cima: um pixel azul, um preto
  std::vector<std::uint8_t> v(18, 0);
  v[2] = 2; v[12] = 2; v[14] = 1; v[16] = 24; v[17] = 0x20;
  v.insert(v.end(), {blue, 0, 0, 0, 0, 0});
  std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(v.data()), static_cast<std::streamsize>(v.size()));
}
void touch(const fs::path& file) { std::ofstream(file) << "x"; }

std::vector<std::string> names(const std::vector<fs::path>& list) {
  std::vector<std::string> out;
  for (const fs::path& p : list) out.push_back(p.filename().string());
  return out;
}
}  // namespace

TEST_CASE("sequências: ordem natural, só PNG e TGA e só os da mesma série") {
  TempDir t;
  for (const char* n : {"f_2.tga", "f_10.tga", "f_1.tga", "g_1.tga", "leia-me.txt", "f_3.png"}) touch(t.dir / n);
  const std::vector<std::string> expected{"f_1.tga", "f_2.tga", "f_10.tga"};
  CHECK(names(listSequence(t.dir / "f_2.tga")) == expected);          // dado um ficheiro: os da mesma série
  fs::remove(t.dir / "g_1.tga"); fs::remove(t.dir / "f_3.png");
  CHECK(names(listSequence(t.dir)) == expected);                      // dada a pasta: tudo o que for imagem
  CHECK_THROWS_AS(listSequence(t.dir / "vazia"), MediaError);
}

TEST_CASE("sequências: abrir e ler frames de TGA") {
  TempDir t;
  for (int i = 1; i <= 3; i++) writeTga(t.dir / ("seq_000" + std::to_string(i) + ".tga"), static_cast<std::uint8_t>(i * 50));
  const auto source = openVideoSource(t.dir, 30, {});
  CHECK(source->frameCount() == 3); CHECK(source->width() == 2); CHECK(source->height() == 1); CHECK(source->fps() == 30);
  CHECK(source->frame(1).data[0] == 100);
  CHECK(source->frame(2).data[0] == 150);
  CHECK_THROWS_AS(source->frame(3), MediaError);
  CHECK_THROWS_AS(source->frame(-1), MediaError);
}

TEST_CASE("sequências: PNG precisa de quem o descodifique") {
  TempDir t;
  touch(t.dir / "a_1.png"); touch(t.dir / "a_2.png");
  CHECK_THROWS_AS(openVideoSource(t.dir, 25, {}), MediaError);
  int calls = 0;
  const ImageDecoder decoder = [&](const fs::path& file, VideoFrame& out) {
    if (file.extension() != ".png") return false;
    calls++;
    out.format = PixelFormat::Bgra8; out.width = out.codedWidth = 4; out.height = out.codedHeight = 2;
    out.data.assign(32, static_cast<std::uint8_t>(calls));
    return true;
  };
  const auto source = openVideoSource(t.dir, 25, decoder);
  CHECK(source->width() == 4); CHECK(source->height() == 2); CHECK(source->frameCount() == 2);
}

TEST_CASE("vídeos: um MOV HAP abre-se e um MOV de outro codec manda importar") {
  const fs::path data = fs::path(TESTDATA_DIR);
  const auto hap = openVideoSource(data / "hap_alpha_snappy.mov", 25, {});
  CHECK(hap->frameCount() == 4); CHECK(hap->width() == 16); CHECK(hap->fps() == doctest::Approx(25));
  const VideoFrame f = hap->frame(0);
  CHECK(f.format == PixelFormat::Dxt5); CHECK(f.width == 16);
  CHECK_THROWS_AS(hap->frame(9), MediaError);

  try {
    openVideoSource(data / "prores.mov", 25, {});
    FAIL("devia ter recusado");
  } catch (const MediaError& e) {
    const std::string text = e.what();
    CHECK(text.find("importa") != std::string::npos);
    CHECK(text.find("apch") != std::string::npos);
  }
  CHECK_THROWS_AS(openVideoSource(data / "nao-existe.mov", 25, {}), MediaError);
  CHECK_THROWS_AS(openVideoSource(data / "hap_dxt1.mov.nada", 25, {}), MediaError);
}

TEST_CASE("videoFrameAt: o frame vem do tempo da camada, com loop, fim parado ou fim escondido") {
  CHECK(videoFrameAt(0, 25, 10, false, true) == 0);
  CHECK(videoFrameAt(0.039, 25, 10, false, true) == 0);
  CHECK(videoFrameAt(0.04, 25, 10, false, true) == 1);
  CHECK(videoFrameAt(9 * 0.04, 25, 10, false, true) == 9);                     // 9 × 0,04 não pode ficar em 8
  double t = 0; for (int i = 0; i < 7; i++) t += 0.04;                        // somado aos bocados, como o motor faz
  CHECK(videoFrameAt(t, 25, 10, false, true) == 7);
  CHECK(videoFrameAt(100, 25, 10, false, true) == 9);                          // fim parado no último
  CHECK(videoFrameAt(100, 25, 10, false, false) == -1);                        // fim escondido
  CHECK(videoFrameAt(0.4, 25, 10, true, false) == 0);                          // loop: dá a volta
  CHECK(videoFrameAt(0.44, 25, 10, true, false) == 1);
  CHECK(videoFrameAt(1e12, 25, 10, true, false) >= 0);
  CHECK(videoFrameAt(-3, 25, 10, false, true) == 0);                           // tempo negativo é o início
  CHECK(videoFrameAt(1, 25, 0, true, true) == -1);                             // sem frames
  CHECK(videoFrameAt(1, 0, 10, true, true) == -1);                             // sem cadência
}
