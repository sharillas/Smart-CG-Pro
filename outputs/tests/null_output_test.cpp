#include <doctest/doctest.h>
#include <smartcg/outputs/null_output.h>

#include <chrono>
#include <cmath>
#include <thread>

using namespace smartcg;

TEST_CASE("o relógio simulado marca 50 frames por segundo") {
  // Mede até três vezes: num PC momentaneamente ocupado, um fio que não corre durante 20 ms perde um frame sem que o relógio tenha culpa.
  bool steady = false;
  for (int attempt = 0; attempt < 3 && !steady; attempt++) {
    NullOutput out(kRate50); REQUIRE(out.start());
    auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < 50; i++) CHECK(out.present(nullptr, true));
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    CHECK(out.stats().delivered == 50);
    steady = std::abs(seconds - 1.0) <= 0.05 && out.stats().dropped == 0;
  }
  CHECK(steady);
}

TEST_CASE("um frame que chega tarde conta como perdido e o relógio não acumula atraso") {
  NullOutput out(kRate50); out.start(); out.present(nullptr, true);
  // 3 frames de atraso. Espera ativa: sleep_for no Windows pode dormir mais 15 ms e passar para o 4.º.
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(70);
  while (std::chrono::steady_clock::now() < until) {}
  out.present(nullptr, true); CHECK(out.stats().dropped == 3);
}

TEST_CASE("uma saída perdida fica perdida e não rebenta") {
  NullOutput out(kRate50); out.start(); out.failNextPresent();
  CHECK_FALSE(out.present(nullptr, true)); CHECK(out.lost()); CHECK_FALSE(out.present(nullptr, true));
}

TEST_CASE("sem marcar o ritmo não espera; e diz quem é") {
  NullOutput out(kRate25); out.start();
  auto begin = std::chrono::steady_clock::now();
  for (int i = 0; i < 100; i++) CHECK(out.present(nullptr, false));
  CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() < 0.2);
  CHECK(out.stats().delivered == 100); CHECK(out.rate().fps() == doctest::Approx(25)); CHECK(out.content() == OutputContent::Fill);
  CHECK(out.name().find("25") != std::string::npos); CHECK_FALSE(out.lost());
}

TEST_CASE("depois de um atraso volta ao ritmo certo") {
  NullOutput out(kRate50); out.start(); out.present(nullptr, true);
  std::this_thread::sleep_for(std::chrono::milliseconds(130));
  out.present(nullptr, true);
  auto begin = std::chrono::steady_clock::now();
  for (int i = 0; i < 10; i++) out.present(nullptr, true);
  CHECK(std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() == doctest::Approx(0.2).epsilon(0.1));
}
