#pragma once

// Ajudas dos testes de render. GOLDEN_DIR, DATA_DIR e ACTUAL_DIR vêm do CMake.

#include <doctest/doctest.h>
#include <smartcg/render/compositor.h>
#include <smartcg/render/gpu_device.h>
#include <smartcg/render/output_pass.h>
#include <smartcg/render/readback.h>
#include <smartcg/render/texture.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

#include "alloc_counter.h"
#include "helpers.h"

namespace doctest {
template <>
struct StringMaker<std::array<int, 4>> {
  static String convert(const std::array<int, 4>& v) {
    return (std::string("{") + std::to_string(v[0]) + ", " + std::to_string(v[1]) + ", " + std::to_string(v[2]) + ", " +
            std::to_string(v[3]) + "}")
        .c_str();
  }
};
}  // namespace doctest

// O píxel (x, y) como {B, G, R, A}.
inline std::array<int, 4> pixel(const std::vector<std::uint8_t>& bgra, int width, int x, int y) {
  const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4;
  return {bgra.at(i), bgra.at(i + 1), bgra.at(i + 2), bgra.at(i + 3)};
}

// Uma textura BGRA premultiplied feita à mão, para testar o desenho de texturas.
inline smartcg::Texture makeTexture(smartcg::GpuDevice& gpu, int width, int height, const std::vector<std::uint8_t>& bgra) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(width);
  desc.Height = static_cast<UINT>(height);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  D3D11_SUBRESOURCE_DATA data{bgra.data(), static_cast<UINT>(width * 4), 0};
  smartcg::Texture t;
  REQUIRE(SUCCEEDED(gpu.device()->CreateTexture2D(&desc, &data, &t.tex)));
  REQUIRE(SUCCEEDED(gpu.device()->CreateShaderResourceView(t.tex.Get(), nullptr, &t.srv)));
  t.width = width;
  t.height = height;
  return t;
}

// Compara com a imagem de referência. Se ela não existir e SMARTCG_UPDATE_GOLDEN=1, grava-a e falha,
// para obrigar a rever a imagem antes de a aceitar.
inline bool matchesGolden(const std::vector<std::uint8_t>& bgra, int width, int height, const std::string& name, int tolerance) {
  const std::filesystem::path golden = std::filesystem::path(GOLDEN_DIR) / name;
  const std::filesystem::path actual = std::filesystem::path(ACTUAL_DIR) / ("atual-" + name);
  if (!std::filesystem::exists(golden)) {
    const char* update = std::getenv("SMARTCG_UPDATE_GOLDEN");
    if (update && std::string(update) == "1") {
      smartcg::savePng(golden, bgra, width, height);
      MESSAGE("referência criada: rever a imagem " << golden.string());
    } else {
      MESSAGE("falta a referência " << golden.string() << " (criar com SMARTCG_UPDATE_GOLDEN=1 e rever)");
    }
    return false;
  }
  int goldenWidth = 0, goldenHeight = 0;
  const std::vector<std::uint8_t> expected = smartcg::loadPngRaw(golden, goldenWidth, goldenHeight);
  if (goldenWidth != width || goldenHeight != height) {
    smartcg::savePng(actual, bgra, width, height);
    MESSAGE("tamanho diferente da referência: " << width << "x" << height << " contra " << goldenWidth << "x" << goldenHeight);
    return false;
  }
  std::size_t different = 0;
  int worst = 0;
  for (std::size_t i = 0; i < bgra.size(); i++) {
    const int d = std::abs(static_cast<int>(bgra[i]) - static_cast<int>(expected[i]));
    if (d > tolerance) different++;
    if (d > worst) worst = d;
  }
  if (different > 0) {
    smartcg::savePng(actual, bgra, width, height);
    MESSAGE(different << " valores fora da tolerância (pior diferença " << worst << "); imagem obtida em " << actual.string());
    return false;
  }
  return true;
}

// Desenha a composição num alvo BGRA de 8 bits com o conteúdo pedido e devolve os píxeis.
inline std::vector<std::uint8_t> renderTo(smartcg::GpuDevice& gpu, smartcg::OutputPass& pass, smartcg::Compositor& compositor, int width,
                                          int height, smartcg::OutputContent content, smartcg::OutputColor color = {}) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(width);
  desc.Height = static_cast<UINT>(height);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET;
  Microsoft::WRL::ComPtr<ID3D11Texture2D> target;
  Microsoft::WRL::ComPtr<ID3D11RenderTargetView> view;
  REQUIRE(SUCCEEDED(gpu.device()->CreateTexture2D(&desc, nullptr, &target)));
  REQUIRE(SUCCEEDED(gpu.device()->CreateRenderTargetView(target.Get(), nullptr, &view)));
  pass.render(compositor.result(), view.Get(), width, height, content, color);
  return smartcg::readBgra8(gpu, target.Get());
}

// O mesmo, com a composição por cima do vídeo de `background` (a antevisão dos monitores sobre uma entrada SDI).
inline std::vector<std::uint8_t> renderOverVideoTo(smartcg::GpuDevice& gpu, smartcg::OutputPass& pass, smartcg::Compositor& compositor,
                                                   smartcg::Compositor& background, int width, int height) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(width);
  desc.Height = static_cast<UINT>(height);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET;
  Microsoft::WRL::ComPtr<ID3D11Texture2D> target;
  Microsoft::WRL::ComPtr<ID3D11RenderTargetView> view;
  REQUIRE(SUCCEEDED(gpu.device()->CreateTexture2D(&desc, nullptr, &target)));
  REQUIRE(SUCCEEDED(gpu.device()->CreateRenderTargetView(target.Get(), nullptr, &view)));
  pass.renderOverVideo(compositor.result(), background.result(), view.Get(), width, height);
  return smartcg::readBgra8(gpu, target.Get());
}
