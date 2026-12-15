#include "monitor_feed.h"

#include <smartcg/core/monitor_frame.h>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

#include "log.h"

namespace smartcg {

MonitorFeed::MonitorFeed(GpuDevice& gpu, int compositionWidth, int compositionHeight) : gpu_(gpu), pass_(gpu) {
  width_ = std::min(kMaxWidth, compositionWidth);
  height_ = std::max(1, static_cast<int>(std::lround(static_cast<double>(width_) * compositionHeight / compositionWidth)));

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(width_);
  desc.Height = static_cast<UINT>(height_);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET;
  D3D11_TEXTURE2D_DESC stagingDesc = desc;
  stagingDesc.Usage = D3D11_USAGE_STAGING;
  stagingDesc.BindFlags = 0;
  stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  for (Image& image : images_) {
    if (FAILED(gpu.device()->CreateTexture2D(&desc, nullptr, &image.target)) ||
        FAILED(gpu.device()->CreateRenderTargetView(image.target.Get(), nullptr, &image.view)) ||
        FAILED(gpu.device()->CreateTexture2D(&stagingDesc, nullptr, &image.staging))) {
      logLine("não consegui criar as imagens dos monitores; o Studio fica sem Programa e Antevisão");
      return;
    }
  }

  // Um nome por processo e por ciclo de frames (os testes criam vários no mesmo processo).
  static std::atomic<int> counter{0};
  const std::string name = "Local\\SmartCGPro.monitores." + std::to_string(GetCurrentProcessId()) + "." + std::to_string(counter++);
  const std::size_t bytes = monitorBytes(width_, height_, kImages);
  const std::wstring wide(name.begin(), name.end());
  HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(static_cast<std::uint64_t>(bytes) >> 32),
                                      static_cast<DWORD>(bytes & 0xFFFFFFFFu), wide.c_str());
  if (!mapping) {
    logLine("não consegui criar a zona de memória dos monitores; o Studio fica sem Programa e Antevisão");
    return;
  }
  void* base = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, bytes);
  if (!base) {
    CloseHandle(mapping);
    logLine("não consegui abrir a zona de memória dos monitores; o Studio fica sem Programa e Antevisão");
    return;
  }
  initMonitor(base, width_, height_, kImages);
  mapping_ = mapping;
  base_ = base;
  name_ = name;
}

MonitorFeed::~MonitorFeed() {
  if (base_) UnmapViewOfFile(base_);
  if (mapping_) CloseHandle(static_cast<HANDLE>(mapping_));
}

void MonitorFeed::capture(int index, ID3D11ShaderResourceView* composite, ID3D11ShaderResourceView* background) {
  Image& image = images_[static_cast<std::size_t>(index)];
  if (!base_ || image.copying || !composite) return;
  if (background) pass_.renderOverVideo(composite, background, image.view.Get(), width_, height_);
  else pass_.render(composite, image.view.Get(), width_, height_, OutputContent::FillKey);
  gpu_.context()->CopyResource(image.staging.Get(), image.target.Get());
  image.copying = true;
}

void MonitorFeed::collect() {
  if (!base_) return;
  ID3D11DeviceContext* context = gpu_.context();
  for (int index = 0; index < kImages; index++) {
    Image& image = images_[static_cast<std::size_t>(index)];
    if (!image.copying) continue;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = context->Map(image.staging.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
    if (hr == DXGI_ERROR_WAS_STILL_DRAWING) continue;  // a gráfica ainda não acabou: fica para o frame seguinte
    image.copying = false;
    if (FAILED(hr)) continue;
    const std::size_t rowBytes = static_cast<std::size_t>(width_) * 4;
    std::uint8_t* dst = beginWrite(base_, index);
    for (int y = 0; y < height_; y++)
      std::memcpy(dst + static_cast<std::size_t>(y) * rowBytes, static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch,
                  rowBytes);
    endWrite(base_, index);
    context->Unmap(image.staging.Get(), 0);
  }
}

}  // namespace smartcg
