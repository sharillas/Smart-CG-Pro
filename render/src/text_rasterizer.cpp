#include <smartcg/render/text_rasterizer.h>

#include <d2d1_1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "win_util.h"

namespace smartcg {

using Microsoft::WRL::ComPtr;

struct TextRasterizer::Impl {
  ComScope com;  // primeiro a entrar, último a sair: o WIC precisa do COM neste fio
  ComPtr<ID2D1Factory1> factory;
  ComPtr<IDWriteFactory> dwrite;
  ComPtr<IWICImagingFactory> wic;
};

TextRasterizer::TextRasterizer() : impl_(std::make_unique<Impl>()) {
  const D2D1_FACTORY_OPTIONS options{};
  check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &options,
                          reinterpret_cast<void**>(impl_->factory.GetAddressOf())),
        "D2D1CreateFactory");
  check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(impl_->dwrite.GetAddressOf())),
        "DWriteCreateFactory");
  check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&impl_->wic)), "o componente de imagens (WIC)");
}

TextRasterizer::~TextRasterizer() = default;

TextPixels TextRasterizer::rasterize(std::wstring_view text, const TextStyle& style) {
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

  // Desenha num bitmap em memória, sem passar pela gráfica.
  ComPtr<IWICBitmap> bitmap;
  check(impl_->wic->CreateBitmap(static_cast<UINT>(width), static_cast<UINT>(height), GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                 &bitmap),
        "criar a imagem do texto");
  const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
      D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
  ComPtr<ID2D1RenderTarget> target;
  check(impl_->factory->CreateWicBitmapRenderTarget(bitmap.Get(), &properties, &target), "CreateWicBitmapRenderTarget");

  ComPtr<ID2D1SolidColorBrush> brush;
  const D2D1_COLOR_F color{static_cast<float>(style.color.r), static_cast<float>(style.color.g), static_cast<float>(style.color.b),
                           static_cast<float>(style.color.a)};
  check(target->CreateSolidColorBrush(color, &brush), "CreateSolidColorBrush");

  target->BeginDraw();
  target->SetTransform(D2D1::Matrix3x2F::Identity());
  target->Clear(D2D1::ColorF(0, 0, 0, 0));
  target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  target->DrawTextLayout(D2D1::Point2F(padLeft, padTop), layout.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
  check(target->EndDraw(), "desenhar o texto");
  target.Reset();  // larga o bitmap antes de o ler

  TextPixels out;
  out.width = width;
  out.height = height;
  out.bgra.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
  {
    const WICRect all{0, 0, width, height};
    ComPtr<IWICBitmapLock> lock;
    check(bitmap->Lock(&all, WICBitmapLockRead, &lock), "ler a imagem do texto");
    UINT stride = 0, bytes = 0;
    BYTE* data = nullptr;
    check(lock->GetStride(&stride), "GetStride");
    check(lock->GetDataPointer(&bytes, &data), "GetDataPointer");
    const std::size_t rowBytes = static_cast<std::size_t>(width) * 4;
    for (int y = 0; y < height; y++)
      std::memcpy(out.bgra.data() + static_cast<std::size_t>(y) * rowBytes, data + static_cast<std::size_t>(y) * stride, rowBytes);
  }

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

}  // namespace smartcg
