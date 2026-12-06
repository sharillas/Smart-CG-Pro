#include <doctest/doctest.h>
#include <smartcg/core/video_format.h>

#include <set>
#include <string>

using namespace smartcg;

TEST_CASE("a tabela de formatos") {
  CHECK(videoFormats().size() == 11);
  const VideoFormat* i50 = findVideoFormat("1080i50");
  REQUIRE(i50);  CHECK(i50->interlaced);  CHECK(i50->tick.num == 50);  CHECK(i50->tick.den == 1);  CHECK(i50->height == 1080);
  const VideoFormat* p59 = findVideoFormat("720p5994");
  REQUIRE(p59);  CHECK(p59->width == 1280);  CHECK(p59->tick.num == 60000);  CHECK(p59->tick.den == 1001);  CHECK(!p59->interlaced);
  CHECK(findVideoFormat("2160p50") == nullptr);  CHECK(findVideoFormat("") == nullptr);
}

TEST_CASE("os identificadores não se repetem e todos se encontram") {
  std::set<std::string> seen;
  for (const VideoFormat& f : videoFormats()) {
    CHECK(seen.insert(std::string(f.id)).second);
    CHECK(findVideoFormat(f.id) == &f);
    CHECK(f.width > 0);  CHECK(f.height > 0);  CHECK(f.tick.num > 0);  CHECK(f.tick.den > 0);
  }
}

TEST_CASE("em entrelaçado o motor dá um passo por campo") {
  CHECK(findVideoFormat("1080i5994")->tick.fps() == doctest::Approx(59.94).epsilon(0.001));
  CHECK(findVideoFormat("1080p25")->tick.fps() == doctest::Approx(25.0));
}
