#include <doctest/doctest.h>
#include <smartcg/core/stall_detector.h>

using namespace smartcg;

TEST_CASE("render parado: só dá sinal quando os frames deixam de avançar durante o limite") {
  StallDetector detector(2.0);
  CHECK_FALSE(detector.stalled(0, 0.0));        // ainda a arrancar
  CHECK_FALSE(detector.stalled(0, 1.9));
  CHECK(detector.stalled(0, 2.1));              // 2 s sem um único frame
  StallDetector running(2.0);
  for (int i = 0; i < 100; i++) CHECK_FALSE(running.stalled(static_cast<std::uint64_t>(i * 25), i * 0.5));
  CHECK_FALSE(running.stalled(2475, 51.0)); CHECK(running.stalled(2475, 51.6));   // parou aos 49,5 s
  CHECK_FALSE(running.stalled(2476, 51.7));     // voltou a andar: recomeça a contar
}
