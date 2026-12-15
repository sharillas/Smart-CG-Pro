#include <doctest/doctest.h>
#include <smartcg/core/media_import.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <thread>

#include "helpers.h"

using namespace smartcg;
namespace fs = std::filesystem;

namespace {

struct TempDir {
  fs::path dir;
  TempDir() {
    static std::atomic<int> counter{0};
    dir = fs::temp_directory_path() / ("smartcg-import-" + std::to_string(counter++) + "-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
  }
  ~TempDir() { std::error_code ec; fs::remove_all(dir, ec); }
};

void touch(const fs::path& file, const std::string& text = "x") { std::ofstream(file, std::ios::binary) << text; }

// Espera que a tarefa deixe de estar em fila ou a correr.
ImportJob finished(const MediaImporter& importer, int id) {
  for (int i = 0; i < 500; i++) {
    for (const ImportJob& job : importer.jobs())
      if (job.id == id && job.state != ImportState::Queued && job.state != ImportState::Running) return job;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  FAIL("a importação não acabou");
  return {};
}

}  // namespace

TEST_CASE("importName deixa só o que é seguro num nome de ficheiro") {
  CHECK(importName("C:/videos/Stinger Final (v2).mov") == "Stinger_Final__v2_");
  CHECK(importName("abertura-01_b.mxf") == "abertura-01_b");
  CHECK(importName("???.mov") == "video");
  CHECK(importName(fs::path(u8"ação.mov")) == "a____o");  // dois bytes por letra acentuada, em UTF-8
}

TEST_CASE("os argumentos do ffmpeg pedem HAP Alpha com Snappy, sem áudio, e acabam no ficheiro de saída") {
  const auto args = hapImportArguments("in put.mov", "out.mov");
  const auto has = [&](const std::string& a, const std::string& b) {
    for (std::size_t i = 0; i + 1 < args.size(); i++)
      if (args[i] == a && args[i + 1] == b) return true;
    return false;
  };
  CHECK(has("-c:v", "hap")); CHECK(has("-format", "hap_alpha")); CHECK(has("-compressor", "snappy")); CHECK(has("-pix_fmt", "rgba"));
  CHECK(has("-i", "in put.mov"));
  CHECK(std::find(args.begin(), args.end(), "-an") != args.end());
  CHECK(args.back() == "out.mov");
}

TEST_CASE("playsAsIs: HAP e imagens tocam como estão; ProRes e outros têm de ser importados") {
  const fs::path data = TESTDATA_DIR;
  CHECK(playsAsIs(data / "hap_dxt1.mov"));
  CHECK(playsAsIs(data / "hap_q_single.mov"));
  CHECK_FALSE(playsAsIs(data / "prores.mov"));
  CHECK(playsAsIs("qualquer/f_0001.png"));
  CHECK(playsAsIs("qualquer/f_0001.tif"));
  CHECK_THROWS_AS(playsAsIs(data / "nao-existe.mov"), MediaError);
  CHECK_THROWS_AS(playsAsIs(data / "nao-existe.mp4"), MediaError);
}

TEST_CASE("uma importação converte para media/ da cena e conta o resultado") {
  TempDir t; touch(t.dir / "entrada.mov");
  std::vector<std::string> seen;
  MediaImporter importer([&](const std::vector<std::string>& args, std::string&) { seen = args; touch(args.back()); return 0; }, [] { return true; });
  const int id = importer.submit("abertura", t.dir / "cena", t.dir / "entrada.mov");
  const ImportJob job = finished(importer, id);
  CHECK(job.state == ImportState::Done);
  CHECK(job.output == "media/entrada.mov");
  CHECK(job.scene == "abertura");
  CHECK(fs::exists(t.dir / "cena" / "media" / "entrada.mov"));
  CHECK(fs::path(seen.back()) == t.dir / "cena" / "media" / "entrada.mov");

  // O mesmo vídeo outra vez não apaga o que lá está.
  const ImportJob second = finished(importer, importer.submit("abertura", t.dir / "cena", t.dir / "entrada.mov"));
  CHECK(second.output == "media/entrada-2.mov");
  CHECK(fs::exists(t.dir / "cena" / "media" / "entrada.mov"));
}

TEST_CASE("quando o ffmpeg falha, a tarefa diz porquê e não deixa ficheiros a meio") {
  TempDir t; touch(t.dir / "mau.mov");
  MediaImporter importer([&](const std::vector<std::string>& args, std::string& log) {
    touch(args.back(), "meio");
    log = "versao\nlinha de contexto\nmau.mov: Invalid data found when processing input\n";
    return 1;
  }, [] { return true; });
  const ImportJob job = finished(importer, importer.submit("c", t.dir / "cena", t.dir / "mau.mov"));
  CHECK(job.state == ImportState::Failed);
  CHECK(job.message.find("Invalid data found") != std::string::npos);
  CHECK(job.message.find("mau.mov") != std::string::npos);
  CHECK_FALSE(fs::exists(t.dir / "cena" / "media" / "mau.mov"));
}

TEST_CASE("submit recusa o que não se pode importar, logo e com a razão") {
  TempDir t; touch(t.dir / "a.mov"); touch(t.dir / "nota.txt");
  MediaImporter without([](const std::vector<std::string>&, std::string&) { return 0; }, [] { return false; });
  CHECK_THROWS_WITH_AS(without.submit("c", t.dir, t.dir / "a.mov"), doctest::Contains("ffmpeg"), MediaError);
  MediaImporter importer([](const std::vector<std::string>&, std::string&) { return 0; }, [] { return true; });
  CHECK_THROWS_AS(importer.submit("c", t.dir, t.dir / "nao-existe.mov"), MediaError);
  CHECK_THROWS_WITH_AS(importer.submit("c", t.dir, t.dir / "nota.txt"), doctest::Contains("só vídeos"), MediaError);
  CHECK(importer.jobs().empty());
}

TEST_CASE("as importações correm uma de cada vez, pela ordem em que chegaram") {
  TempDir t; touch(t.dir / "um.mov"); touch(t.dir / "dois.mov");
  std::atomic<int> running{0}, most{0};
  std::vector<std::string> order; std::mutex orderMutex;
  MediaImporter importer([&](const std::vector<std::string>& args, std::string&) {
    const int now = ++running; most = std::max(most.load(), now);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    touch(args.back());
    { std::lock_guard<std::mutex> lock(orderMutex); order.push_back(fs::path(args.back()).stem().string()); }
    --running; return 0;
  }, [] { return true; });
  const int a = importer.submit("c", t.dir / "cena", t.dir / "um.mov");
  const int b = importer.submit("c", t.dir / "cena", t.dir / "dois.mov");
  finished(importer, a); finished(importer, b);
  CHECK(most == 1);
  CHECK(order == std::vector<std::string>{"um", "dois"});
}

TEST_CASE("ao destruir, o onStop interrompe a conversão que estiver a meio") {
  TempDir t; touch(t.dir / "longo.mov");
  std::atomic<bool> stop{false}, started{false};
  {
    MediaImporter importer([&](const std::vector<std::string>&, std::string&) {
      started = true;
      for (int i = 0; i < 1000 && !stop; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
      return 1;
    }, [] { return true; }, [&] { stop = true; });
    importer.submit("c", t.dir / "cena", t.dir / "longo.mov");
    for (int i = 0; i < 200 && !started; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(started);
  }                                                    // se o onStop não corresse, isto esperava 10 s
  CHECK(stop);
}
