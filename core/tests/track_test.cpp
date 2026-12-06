#include <doctest/doctest.h>
#include <smartcg/core/easing.h>
#include <smartcg/core/time.h>
#include <smartcg/core/track.h>
#include <stdexcept>

using namespace smartcg;

TEST_CASE("cadências") {
  CHECK(kRate50.frameDuration() == doctest::Approx(0.02));
  CHECK(kRate5994.fps() == doctest::Approx(59.94).epsilon(0.0001));
}

TEST_CASE("curvas") {
  CHECK(ease(Easing::Linear, 0.25) == doctest::Approx(0.25));
  CHECK(ease(Easing::EaseIn, 0.5) == doctest::Approx(0.125));      // t^3
  CHECK(ease(Easing::EaseOut, 0.5) == doctest::Approx(0.875));     // 1-(1-t)^3
  CHECK(ease(Easing::EaseInOut, 0.5) == doctest::Approx(0.5));
  CHECK(ease(Easing::Hold, 0.99) == doctest::Approx(0.0));
  CHECK(ease(Easing::Hold, 1.0) == doctest::Approx(1.0));
  CHECK_THROWS_AS(easingFromName("salto"), std::invalid_argument);
}

TEST_CASE("trilho") {
  Track t({{0.0, 0.0}, {0.4, 1.0, Easing::EaseOut}});
  CHECK(t.at(-1) == doctest::Approx(0.0));   // antes da primeira chave
  CHECK(t.at(0.2) == doctest::Approx(0.875));
  CHECK(t.at(9) == doctest::Approx(1.0));    // depois da última
  CHECK(Track().empty());
  CHECK_THROWS(Track({{0.4, 1.0}, {0.1, 0.0}}));
}
