#pragma once

#include <smartcg/core/media.h>

#include <cstddef>
#include <cstdint>

namespace smartcg {

// Lê um ficheiro TGA (cor verdadeira ou cinzento, com ou sem compressão RLE, 8, 24 ou 32 bits) para BGRA, de cima para baixo.
// O alfa vem como está no ficheiro (sem multiplicar). Lança MediaError.
VideoFrame decodeTga(const std::uint8_t* data, std::size_t size);

}  // namespace smartcg
