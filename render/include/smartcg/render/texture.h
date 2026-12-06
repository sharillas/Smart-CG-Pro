#pragma once

#include <smartcg/render/gpu_device.h>

#include <d3d11.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>

namespace smartcg {

// Uma textura BGRA premultiplied pronta a desenhar.
struct Texture {
  Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
  int width = 0, height = 0;
};

// Cria uma textura já com os píxeis (BGRA premultiplied, `stride` bytes por linha). Não usa o contexto
// imediato da gráfica, por isso pode ser chamada de um fio que não seja o de render.
// Lança std::runtime_error se o tamanho for inválido ou a gráfica recusar.
Texture uploadBgra(GpuDevice& gpu, const std::uint8_t* bgra, int width, int height, std::size_t stride);

}  // namespace smartcg
