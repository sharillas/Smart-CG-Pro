#pragma once

#include <string_view>

namespace smartcg {

// A norma do sinal que uma saída entrega. O grafismo é sempre desenhado em SDR Rec. 709; cada saída
// converte-o para a sua norma no passo final (ver docs/DESENHO-FASE-8.md).
enum class ColorSpace {
  Rec709,   // o sinal passa como está
  Rec2020,  // primárias de Rec. 2020, a mesma curva de gama 2,4
  Hlg,      // Rec. 2020 com a curva HLG (ARIB STD-B67); o branco do grafismo a 75 % do sinal
  Pq,       // Rec. 2020 com a curva PQ (SMPTE ST 2084); o branco do grafismo a 203 nits
};

// A gama do sinal: total (0 a 255) ou legal (16 a 235).
enum class SignalRange { Full, Legal };

struct Rgb {
  float r = 0, g = 0, b = 0;
};

// "rec709" "rec2020" "hlg" "pq"; lança std::invalid_argument
ColorSpace colorSpaceFromName(std::string_view name);
std::string_view nameOf(ColorSpace space);
// "full" "legal"; lança std::invalid_argument
SignalRange signalRangeFromName(std::string_view name);
std::string_view nameOf(SignalRange range);

// O sinal de uma cor já sem premultiplicar (cada canal de 0 a 1) na norma e na gama pedidas.
// É a referência em C++ do shader de saída: os dois têm de dar o mesmo.
Rgb convertSignal(Rgb straight, ColorSpace space, SignalRange range);

// As curvas, de 0 a 1.
float pqEncode(float nitsOver10000);  // a luz absoluta (nits / 10000) para o sinal PQ
float hlgEncode(float sceneLight);    // a luz de cena relativa para o sinal HLG

inline constexpr float kSdrWhiteNits = 203.0f;  // o branco do grafismo em HDR (BT.2408)
inline constexpr float kHlgDisplayNits = 1000.0f;
inline constexpr float kHlgGamma = 1.2f;

}  // namespace smartcg
