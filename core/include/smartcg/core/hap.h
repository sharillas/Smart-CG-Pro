#pragma once

#include <smartcg/core/media.h>

#include <cstddef>
#include <cstdint>

namespace smartcg {

// Descodifica um frame HAP (o conteúdo de uma amostra do MOV) para blocos que a placa gráfica lê diretamente.
// Aceita HAP, HAP Alpha e HAP Q, com ou sem Snappy e com ou sem blocos ("chunks"). `width` e `height` são o tamanho a
// mostrar. Lança MediaError se o frame estiver estragado ou for de um tipo que não se toca (HAP Q Alpha, HAP R).
void decodeHapFrame(const std::uint8_t* data, std::size_t size, int width, int height, VideoFrame& out);

}  // namespace smartcg
