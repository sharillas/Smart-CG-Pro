#include <smartcg/render/texture.h>

#include <stdexcept>

#include "win_util.h"

namespace smartcg {

Texture uploadBgra(GpuDevice& gpu, const std::uint8_t* bgra, int width, int height, std::size_t stride) {
  if (!bgra || width < 1 || height < 1 || stride < static_cast<std::size_t>(width) * 4)
    throw std::runtime_error("textura com tamanho inválido");

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(width);
  desc.Height = static_cast<UINT>(height);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  const D3D11_SUBRESOURCE_DATA data{bgra, static_cast<UINT>(stride), 0};

  Texture texture;
  check(gpu.device()->CreateTexture2D(&desc, &data, &texture.tex), "CreateTexture2D");
  check(gpu.device()->CreateShaderResourceView(texture.tex.Get(), nullptr, &texture.srv), "CreateShaderResourceView");
  texture.width = width;
  texture.height = height;
  return texture;
}

}  // namespace smartcg
