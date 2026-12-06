#pragma once

#include <smartcg/render/gpu_device.h>

#include <cstddef>
#include <cstdint>

namespace smartcg {

// Um alvo BGRA de 8 bits e o caminho de volta para a memória: desenha-se nele (OutputPass) e lê-se para um
// buffer, inteiro ou só um campo. Tudo é criado no construtor; ler não aloca. Usar só do fio de render.
class FrameReadback {
 public:
  FrameReadback(GpuDevice& gpu, int width, int height);  // lança std::runtime_error

  ID3D11RenderTargetView* target() const { return view_.Get(); }
  int width() const { return width_; }
  int height() const { return height_; }

  // Copia o alvo para `dst` (`dstStride` bytes por linha, pelo menos width × 4).
  // `field`: -1 todas as linhas; 0 as pares; 1 as ímpares; as outras linhas de `dst` não são tocadas.
  // false se a gráfica falhar (por exemplo, se se perdeu).
  bool read(std::uint8_t* dst, std::size_t dstStride, int field);

 private:
  GpuDevice& gpu_;
  int width_, height_;
  Microsoft::WRL::ComPtr<ID3D11Texture2D> target_, staging_;
  Microsoft::WRL::ComPtr<ID3D11RenderTargetView> view_;
};

}  // namespace smartcg
