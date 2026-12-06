#include <smartcg/render/frame_readback.h>

#include <smartcg/core/fields.h>

#include <stdexcept>

#include "win_util.h"

namespace smartcg {

FrameReadback::FrameReadback(GpuDevice& gpu, int width, int height) : gpu_(gpu), width_(width), height_(height) {
  if (width < 1 || height < 1) throw std::runtime_error("alvo de leitura com tamanho inválido");

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(width);
  desc.Height = static_cast<UINT>(height);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET;
  check(gpu_.device()->CreateTexture2D(&desc, nullptr, &target_), "CreateTexture2D (alvo de leitura)");
  check(gpu_.device()->CreateRenderTargetView(target_.Get(), nullptr, &view_), "CreateRenderTargetView (alvo de leitura)");

  desc.Usage = D3D11_USAGE_STAGING;
  desc.BindFlags = 0;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  check(gpu_.device()->CreateTexture2D(&desc, nullptr, &staging_), "CreateTexture2D (leitura)");
}

bool FrameReadback::read(std::uint8_t* dst, std::size_t dstStride, int field) {
  if (!dst || dstStride < static_cast<std::size_t>(width_) * 4) return false;
  ID3D11DeviceContext* context = gpu_.context();
  context->CopyResource(staging_.Get(), target_.Get());
  D3D11_MAPPED_SUBRESOURCE mapped{};
  if (FAILED(context->Map(staging_.Get(), 0, D3D11_MAP_READ, 0, &mapped)) || !mapped.pData) return false;
  copyRows(dst, dstStride, static_cast<const std::uint8_t*>(mapped.pData), mapped.RowPitch, static_cast<std::size_t>(width_) * 4, height_, field);
  context->Unmap(staging_.Get(), 0);
  return true;
}

}  // namespace smartcg
