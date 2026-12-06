#pragma once

#include <cstddef>
#include <cstdint>

namespace smartcg {

// Copia linhas de uma imagem para outra. `field`: -1 todas as linhas; 0 as linhas 0, 2, 4…; 1 as linhas 1, 3, 5…
// De cada linha escolhida copiam-se `bytesPerRow` bytes; as outras linhas do destino não são tocadas.
void copyRows(std::uint8_t* dst, std::size_t dstStride, const std::uint8_t* src, std::size_t srcStride, std::size_t bytesPerRow,
              int height, int field);

// O índice do próximo frame a agendar numa placa que vai no instante `streamTime` (nas mesmas unidades de
// `frameDuration`): nunca atrás do que a placa já está a mostrar.
std::int64_t nextScheduleIndex(std::int64_t next, std::int64_t streamTime, std::int64_t frameDuration);

}  // namespace smartcg
