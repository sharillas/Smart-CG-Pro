#include <smartcg/render/gpu_device.h>

#include <d3d10.h>
#include <dxgi.h>

#include <stdexcept>

#include "win_util.h"

namespace smartcg {

using Microsoft::WRL::ComPtr;

GpuDevice GpuDevice::create(bool warp) {
  GpuDevice gpu;
  const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
  const D3D_DRIVER_TYPE type = warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
  const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;  // preciso para o Direct2D desenhar texto nas texturas

  HRESULT hr = D3D11CreateDevice(nullptr, type, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &gpu.device_, nullptr, &gpu.context_);
  if (hr == E_INVALIDARG)  // sistemas que não conhecem o nível 11_1
    hr = D3D11CreateDevice(nullptr, type, nullptr, flags, levels + 1, 1, D3D11_SDK_VERSION, &gpu.device_, nullptr, &gpu.context_);
  if (FAILED(hr)) throw std::runtime_error("não há Direct3D 11 nesta máquina (" + hresultText(hr) + ")");

  // O contexto é usado por mais de um fio (render e janelas de saída); o Direct3D serializa as chamadas.
  ComPtr<ID3D10Multithread> multithread;
  if (SUCCEEDED(gpu.context_.As(&multithread))) multithread->SetMultithreadProtected(TRUE);

  ComPtr<IDXGIDevice> dxgiDevice;
  ComPtr<IDXGIAdapter> adapter;
  DXGI_ADAPTER_DESC desc{};
  if (SUCCEEDED(gpu.device_.As(&dxgiDevice)) && SUCCEEDED(dxgiDevice->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetDesc(&desc)))
    gpu.adapterName_ = desc.Description;
  return gpu;
}

bool GpuDevice::removed() const { return device_->GetDeviceRemovedReason() != S_OK; }

}  // namespace smartcg
