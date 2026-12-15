#pragma once

#include <smartcg/render/gpu_device.h>

namespace smartcg {

// Os valores que mudam em cada desenho; a mesma forma do cbuffer dos shaders.
struct DrawConstants {
  float rect[4];
  float target[4];
  float color[4];
};

// Desenha retângulos em píxeis do alvo com o pixel shader que lhe derem.
class QuadDrawer {
 public:
  explicit QuadDrawer(GpuDevice& gpu);

  // Prepara o pipeline: geometria, vertex shader, constantes, amostrador e rasterizador.
  void bind();
  // Desenha um retângulo. Não aloca memória.
  // `second`, se vier, vai para a textura 1 do shader (a 0 é `texture`).
  void draw(const DrawConstants& constants, ID3D11PixelShader* shader, ID3D11ShaderResourceView* texture, ID3D11ShaderResourceView* second = nullptr);
  // Só se desenha dentro deste retângulo (em píxeis do alvo), até clearClip. bind() começa sem recorte.
  void setClip(float left, float top, float right, float bottom);
  void clearClip();
  // Larga a textura, para ela poder voltar a ser alvo de render.
  void unbindTexture();

 private:
  GpuDevice& gpu_;
  Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader_;
  Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
  Microsoft::WRL::ComPtr<ID3D11Buffer> vertices_, constants_;
  Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
  Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer_;
};

}  // namespace smartcg
