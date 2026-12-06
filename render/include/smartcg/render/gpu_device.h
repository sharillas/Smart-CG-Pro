#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include <string>

namespace smartcg {

// O dispositivo Direct3D 11 e o seu contexto imediato.
class GpuDevice {
 public:
  // `warp` usa o render por software do Windows (igual em qualquer máquina; serve para testes).
  // Lança std::runtime_error se não houver Direct3D 11.
  static GpuDevice create(bool warp);

  ID3D11Device* device() const { return device_.Get(); }
  ID3D11DeviceContext* context() const { return context_.Get(); }
  std::wstring adapterName() const { return adapterName_; }
  bool removed() const;  // a placa foi removida ou o driver reiniciou

 private:
  GpuDevice() = default;

  Microsoft::WRL::ComPtr<ID3D11Device> device_;
  Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
  std::wstring adapterName_;
};

}  // namespace smartcg
