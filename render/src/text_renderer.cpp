#include <smartcg/render/text_renderer.h>

#include <d2d1_1.h>
#include <dwrite.h>
#include <dxgi.h>

#include <algorithm>
#include <cmath>

#include "win_util.h"

namespace smartcg {

using Microsoft::WRL::ComPtr;

struct TextRenderer::Impl {
  explicit Impl(GpuDevice& g) : gpu(g) {}
  GpuDevice& gpu;
  ComPtr<ID2D1Factory1> factory;
  ComPtr<ID2D1Device> device;
  ComPtr<ID2D1DeviceContext> context;
  ComPtr<IDWriteFactory> dwrite;
};

TextRenderer::TextRenderer(GpuDevice& gpu) : impl_(std::make_unique<Impl>(gpu)) {
  const D2D1_FACTORY_OPTIONS options{};
  check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &options,
                          reinterpret_cast<void**>(impl_->factory.GetAddressOf())),
        "D2D1CreateFactory");
  ComPtr<ID3D11Device> d3d(gpu.device());
  ComPtr<IDXGIDevice> dxgiDevice;
  check(d3d.As(&dxgiDevice), "IDXGIDevice");
  check(impl_->factory->CreateDevice(dxgiDevice.Get(), &impl_->device), "ID2D1Factory1::CreateDevice");
  check(impl_->device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &impl_->context), "CreateDeviceContext");
  check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(impl_->dwrite.GetAddressOf())),
        "DWriteCreateFactory");
}

TextRenderer::~TextRenderer() = default;

TextTexture TextRenderer::render(std::wstring_view text, const TextStyle& style) {
  const float size = std::clamp(style.size, 1.0f, 2000.0f);
  const auto weight = static_cast<DWRITE_FONT_WEIGHT>(std::clamp(style.weight, 1, 999));

  ComPtr<IDWriteTextFormat> format;
  HRESULT hr = impl_->dwrite->CreateTextFormat(style.family.c_str(), nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                               DWRITE_FONT_STRETCH_NORMAL, size, L"pt-PT", &format);
  if (FAILED(hr))  // nome de fonte impossível: usa a fonte do sistema
    hr = impl_->dwrite->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
                                         L"pt-PT", &format);
  check(hr, "CreateTextFormat");
  format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

  // Mede primeiro numa caixa enorme; depois encolhe a caixa ao texto para saber o que sai fora dela.
  ComPtr<IDWriteTextLayout> layout;
  check(impl_->dwrite->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()), format.Get(), 1.0e6f, 1.0e6f, &layout),
        "CreateTextLayout");
  DWRITE_TEXT_METRICS metrics{};
  check(layout->GetMetrics(&metrics), "GetMetrics");
  const float boxWidth = std::max(metrics.widthIncludingTrailingWhitespace, 1.0f), boxHeight = std::max(metrics.height, 1.0f);
  layout->SetMaxWidth(boxWidth);
  layout->SetMaxHeight(boxHeight);
  DWRITE_OVERHANG_METRICS overhang{};
  layout->GetOverhangMetrics(&overhang);
  const auto pad = [](float v) { return std::clamp(std::ceil(std::max(v, 0.0f)), 0.0f, 256.0f); };
  const float padLeft = pad(overhang.left), padTop = pad(overhang.top), padRight = pad(overhang.right), padBottom = pad(overhang.bottom);

  const int width = std::clamp(static_cast<int>(std::ceil(boxWidth + padLeft + padRight)), 1, kMaxSide);
  const int height = std::clamp(static_cast<int>(std::ceil(boxHeight + padTop + padBottom)), 1, kMaxSide);

  TextTexture out;
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(width);
  desc.Height = static_cast<UINT>(height);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  check(impl_->gpu.device()->CreateTexture2D(&desc, nullptr, &out.texture.tex), "CreateTexture2D (texto)");
  check(impl_->gpu.device()->CreateShaderResourceView(out.texture.tex.Get(), nullptr, &out.texture.srv), "CreateShaderResourceView (texto)");
  out.texture.width = width;
  out.texture.height = height;

  ComPtr<IDXGISurface> surface;
  check(out.texture.tex.As(&surface), "IDXGISurface");
  const D2D1_BITMAP_PROPERTIES1 properties = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
  ComPtr<ID2D1Bitmap1> bitmap;
  check(impl_->context->CreateBitmapFromDxgiSurface(surface.Get(), &properties, &bitmap), "CreateBitmapFromDxgiSurface");

  ID2D1DeviceContext* context = impl_->context.Get();
  ComPtr<ID2D1SolidColorBrush> brush;
  const D2D1_COLOR_F color{static_cast<float>(style.color.r), static_cast<float>(style.color.g), static_cast<float>(style.color.b),
                           static_cast<float>(style.color.a)};
  check(context->CreateSolidColorBrush(color, &brush), "CreateSolidColorBrush");

  context->SetTarget(bitmap.Get());
  context->SetDpi(96.0f, 96.0f);
  context->BeginDraw();
  context->SetTransform(D2D1::Matrix3x2F::Identity());
  context->Clear(D2D1::ColorF(0, 0, 0, 0));
  context->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  context->DrawTextLayout(D2D1::Point2F(padLeft, padTop), layout.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
  hr = context->EndDraw();
  context->SetTarget(nullptr);
  check(hr, "desenhar o texto");

  switch (style.align) {
    case TextAlign::Left:
      out.originX = padLeft;
      break;
    case TextAlign::Center:
      out.originX = padLeft + boxWidth * 0.5f;
      break;
    case TextAlign::Right:
      out.originX = padLeft + boxWidth;
      break;
  }
  out.originY = padTop;
  return out;
}

std::wstring widen(std::string_view utf8) {
  if (utf8.empty()) return {};
  const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  if (length <= 0) return {};
  std::wstring wide(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
  return wide;
}

}  // namespace smartcg
