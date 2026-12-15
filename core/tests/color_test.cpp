#include <doctest/doctest.h>
#include <smartcg/core/color.h>

#include <stdexcept>

using namespace smartcg;

namespace {
bool close(float a, float b, float tolerance = 0.002f) { return a - b < tolerance && b - a < tolerance; }
}  // namespace

TEST_CASE("as normas e as gamas têm nome, e um nome desconhecido diz quais há") {
  for (ColorSpace s : {ColorSpace::Rec709, ColorSpace::Rec2020, ColorSpace::Hlg, ColorSpace::Pq}) CHECK(colorSpaceFromName(nameOf(s)) == s);
  CHECK(signalRangeFromName("legal") == SignalRange::Legal);
  CHECK(signalRangeFromName("full") == SignalRange::Full);
  CHECK_THROWS_AS(colorSpaceFromName("dolby"), std::invalid_argument);
  CHECK_THROWS_AS(signalRangeFromName("larga"), std::invalid_argument);
}

TEST_CASE("Rec. 709 em gama total deixa o sinal como está") {
  const Rgb c = convertSignal({0.25f, 0.5f, 0.75f}, ColorSpace::Rec709, SignalRange::Full);
  CHECK(close(c.r, 0.25f, 1e-6f));
  CHECK(close(c.g, 0.5f, 1e-6f));
  CHECK(close(c.b, 0.75f, 1e-6f));
}

TEST_CASE("a gama legal põe o preto em 16 e o branco em 235") {
  const Rgb black = convertSignal({0, 0, 0}, ColorSpace::Rec709, SignalRange::Legal);
  const Rgb white = convertSignal({1, 1, 1}, ColorSpace::Rec709, SignalRange::Legal);
  CHECK(close(black.g * 255.0f, 16.0f, 1e-3f));
  CHECK(close(white.g * 255.0f, 235.0f, 1e-3f));
  // O que passa de 1 não passa de 235.
  CHECK(close(convertSignal({2, 2, 2}, ColorSpace::Rec709, SignalRange::Legal).r * 255.0f, 235.0f, 1e-3f));
}

TEST_CASE("em Rec. 2020 o cinzento continua cinzento e o vermelho puro muda de primárias") {
  const Rgb grey = convertSignal({0.5f, 0.5f, 0.5f}, ColorSpace::Rec2020, SignalRange::Full);
  CHECK(close(grey.r, grey.g, 1e-4f));
  CHECK(close(grey.g, grey.b, 1e-4f));
  const Rgb white = convertSignal({1, 1, 1}, ColorSpace::Rec2020, SignalRange::Full);
  CHECK(close(white.r, 1.0f, 1e-4f));
  // O vermelho de Rec. 709 cabe dentro do gamut de Rec. 2020: sobra verde e azul (valores calculados com a matriz da norma).
  const Rgb red = convertSignal({1, 0, 0}, ColorSpace::Rec2020, SignalRange::Full);
  CHECK(close(red.r, 0.8235f));
  CHECK(close(red.g, 0.3284f));
  CHECK(close(red.b, 0.1804f));
}

TEST_CASE("em PQ o branco do grafismo está a 203 nits, a 58 % do sinal, e o preto em zero") {
  const Rgb white = convertSignal({1, 1, 1}, ColorSpace::Pq, SignalRange::Full);
  CHECK(close(white.r, 0.5807f));
  CHECK(close(white.g, 0.5807f));
  CHECK(close(white.b, 0.5807f));
  CHECK(convertSignal({0, 0, 0}, ColorSpace::Pq, SignalRange::Full).g == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(close(convertSignal({0.5f, 0.5f, 0.5f}, ColorSpace::Pq, SignalRange::Full).g, 0.4156f));
  CHECK(close(pqEncode(1.0f), 1.0f, 1e-5f));  // 10000 nits é o topo da curva
}

TEST_CASE("em HLG o branco do grafismo está a 75 % do sinal") {
  const Rgb white = convertSignal({1, 1, 1}, ColorSpace::Hlg, SignalRange::Full);
  CHECK(close(white.r, 0.75f, 0.003f));
  CHECK(close(white.b, 0.75f, 0.003f));
  CHECK(close(convertSignal({0.5f, 0.5f, 0.5f}, ColorSpace::Hlg, SignalRange::Full).g, 0.4456f));
  CHECK(close(hlgEncode(1.0f), 1.0f, 1e-4f));
  CHECK(close(hlgEncode(1.0f / 12.0f), 0.5f, 1e-4f));  // o ponto de junção das duas partes da curva
}

TEST_CASE("a conversão e a gama legal compõem-se: HDR em gama legal") {
  const Rgb white = convertSignal({1, 1, 1}, ColorSpace::Pq, SignalRange::Legal);
  CHECK(close(white.g, (16.0f + 219.0f * 0.5807f) / 255.0f));
}
