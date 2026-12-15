#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace smartcg {

// Os osciloscópios para ver o programa.
enum class ScopeMode {
  Waveform,  // luma de cada coluna do quadro, de 0 (em baixo) a 100 % (em cima)
  Parade,    // vermelho, verde e azul lado a lado, cada um com a sua forma de onda
  Vector,    // a cor (Cb, Cr de Rec. 709) de cada píxel à volta do centro
};

// "waveform" "parade" "vector"; lança std::invalid_argument
ScopeMode scopeModeFromName(std::string_view name);
std::string_view nameOf(ScopeMode mode);

// Desenha o osciloscópio de um frame BGRA de 8 bits (width x height, linhas seguidas, sem alfa a contar)
// numa imagem BGRA de outWidth x outHeight, com fundo escuro e a escala de 0 a 100 %.
std::vector<std::uint8_t> renderScope(const std::uint8_t* bgra, int width, int height, ScopeMode mode, int outWidth, int outHeight);

}  // namespace smartcg
