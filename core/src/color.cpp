#include <smartcg/core/color.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace smartcg {
namespace {

constexpr float kSdrGamma = 2.4f;

float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }

// Matriz de Rec. 709 para Rec. 2020, em luz linear (BT.2087). Cada linha soma 1: o cinzento mantém-se cinzento.
Rgb toRec2020(Rgb c) {
  return {0.6274f * c.r + 0.3293f * c.g + 0.0433f * c.b, 0.0691f * c.r + 0.9195f * c.g + 0.0114f * c.b,
          0.0164f * c.r + 0.0880f * c.g + 0.8956f * c.b};
}

}  // namespace

ColorSpace colorSpaceFromName(std::string_view name) {
  if (name == "rec709") return ColorSpace::Rec709;
  if (name == "rec2020") return ColorSpace::Rec2020;
  if (name == "hlg") return ColorSpace::Hlg;
  if (name == "pq") return ColorSpace::Pq;
  throw std::invalid_argument("norma de cor desconhecida \"" + std::string(name) + "\": use rec709, rec2020, hlg ou pq");
}

std::string_view nameOf(ColorSpace space) {
  switch (space) {
    case ColorSpace::Rec709:
      return "rec709";
    case ColorSpace::Rec2020:
      return "rec2020";
    case ColorSpace::Hlg:
      return "hlg";
    case ColorSpace::Pq:
      return "pq";
  }
  return "rec709";
}

SignalRange signalRangeFromName(std::string_view name) {
  if (name == "full") return SignalRange::Full;
  if (name == "legal") return SignalRange::Legal;
  throw std::invalid_argument("gama desconhecida \"" + std::string(name) + "\": use full ou legal");
}

std::string_view nameOf(SignalRange range) { return range == SignalRange::Legal ? "legal" : "full"; }

float pqEncode(float y) {
  constexpr float m1 = 2610.0f / 16384.0f, m2 = 2523.0f / 4096.0f * 128.0f, c1 = 3424.0f / 4096.0f, c2 = 2413.0f / 4096.0f * 32.0f,
                  c3 = 2392.0f / 4096.0f * 32.0f;
  const float p = std::pow(clamp01(y), m1);
  return std::pow((c1 + c2 * p) / (1.0f + c3 * p), m2);
}

float hlgEncode(float e) {
  constexpr float a = 0.17883277f, b = 0.28466892f, c = 0.55991073f;
  e = std::max(0.0f, e);
  return e <= 1.0f / 12.0f ? std::sqrt(3.0f * e) : a * std::log(12.0f * e - b) + c;
}

Rgb convertSignal(Rgb in, ColorSpace space, SignalRange range) {
  Rgb out{clamp01(in.r), clamp01(in.g), clamp01(in.b)};
  if (space != ColorSpace::Rec709) {
    // Do sinal para luz linear (1,0 é o branco SDR), para as primárias de Rec. 2020, e de volta ao sinal da norma.
    const Rgb light = toRec2020({std::pow(out.r, kSdrGamma), std::pow(out.g, kSdrGamma), std::pow(out.b, kSdrGamma)});
    auto channel = [&](float l) {
      switch (space) {
        case ColorSpace::Pq:
          return pqEncode(l * kSdrWhiteNits / 10000.0f);
        case ColorSpace::Hlg:
          return hlgEncode(std::pow(std::max(0.0f, l) * kSdrWhiteNits / kHlgDisplayNits, 1.0f / kHlgGamma));
        default:
          return std::pow(clamp01(l), 1.0f / kSdrGamma);
      }
    };
    out = {clamp01(channel(light.r)), clamp01(channel(light.g)), clamp01(channel(light.b))};
  }
  if (range == SignalRange::Legal) {
    auto legal = [](float v) { return (16.0f + 219.0f * v) / 255.0f; };
    out = {legal(out.r), legal(out.g), legal(out.b)};
  }
  return out;
}

}  // namespace smartcg
