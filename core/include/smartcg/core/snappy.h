#pragma once

#include <smartcg/core/media.h>

#include <cstddef>
#include <cstdint>

namespace smartcg {

// O tamanho que o Snappy diz que o resultado vai ter; lança MediaError se o início do fluxo estiver errado.
std::size_t snappyLength(const std::uint8_t* in, std::size_t size);

// Descomprime um fluxo Snappy (o formato simples, sem tramas) para `out`, que tem de ter exatamente `snappyLength` bytes.
// Lança MediaError se o fluxo estiver truncado ou apontar para fora do que já escreveu.
void snappyUncompress(const std::uint8_t* in, std::size_t size, std::uint8_t* out, std::size_t outSize);

}  // namespace smartcg
