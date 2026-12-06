#pragma once

#include <d3d11.h>
#include <wrl/client.h>

namespace smartcg {

// Uma textura BGRA premultiplied pronta a desenhar.
struct Texture {
  Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
  int width = 0, height = 0;
};

}  // namespace smartcg
