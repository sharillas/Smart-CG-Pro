#pragma once

// A imagem de uma entrada SDI (UYVY, 4:2:2 de 8 bits, gama legal) reduzida para o fundo dos monitores do Studio.

#include <cstdint>

namespace smartcg {

// De quanto em quanto se tira um píxel (e uma linha) para a imagem não passar de `maxWidth` de largura: 1920 → 2, 3840 → 4.
int inputStep(int sourceWidth, int maxWidth);

// Converte para BGRA opaco, tirando um píxel e uma linha em cada `step`. `dst` tem (largura/step) × (altura/step) × 4 bytes.
// `rec709`: a norma de HD e UHD; falso usa a Rec. 601 (SD). Uma conta de inteiros: corre no fio da placa sem alocar.
void uyvyToBgra(const std::uint8_t* src, int rowBytes, int sourceWidth, int sourceHeight, int step, bool rec709, std::uint8_t* dst);

}  // namespace smartcg
