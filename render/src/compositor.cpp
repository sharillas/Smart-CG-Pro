#include <smartcg/render/compositor.h>

#include <stdexcept>

#include "quad_drawer.h"
#include "shaders/rect_ps.h"
#include "shaders/texture_ps.h"
#include "shaders/video_ps.h"
#include "win_util.h"

namespace smartcg {
namespace {

constexpr int kMinSide = 16, kMaxSide = 16384;

// O retângulo final no alvo, depois do deslocamento e da escala em torno do centro do quadro.
struct FinalRect {
  float x, y, width, height;
};

FinalRect place(const Placement& p, int targetWidth, int targetHeight) {
  const float cx = static_cast<float>(targetWidth) * 0.5f, cy = static_cast<float>(targetHeight) * 0.5f;
  return {cx + (p.x - cx) * p.scale + p.offsetX, cy + (p.y - cy) * p.scale + p.offsetY, p.width * p.scale, p.height * p.scale};
}

}  // namespace

Compositor::Compositor(GpuDevice& gpu, int width, int height) : gpu_(gpu), width_(width), height_(height) {
  if (width < kMinSide || width > kMaxSide || height < kMinSide || height > kMaxSide)
    throw std::invalid_argument("a composição tem de ter entre 16 e 16384 píxeis de lado");
  ID3D11Device* device = gpu_.device();
  quad_ = std::make_unique<QuadDrawer>(gpu_);

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = static_cast<UINT>(width);
  desc.Height = static_cast<UINT>(height);
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  check(device->CreateTexture2D(&desc, nullptr, &target_), "CreateTexture2D (composição)");
  check(device->CreateRenderTargetView(target_.Get(), nullptr, &targetRtv_), "CreateRenderTargetView");
  check(device->CreateShaderResourceView(target_.Get(), nullptr, &targetView_), "CreateShaderResourceView");

  // Mistura premultiplied: resultado = fonte + destino × (1 − alfa da fonte), na cor e no alfa.
  D3D11_BLEND_DESC blendDesc{};
  auto& rt = blendDesc.RenderTarget[0];
  rt.BlendEnable = TRUE;
  rt.SrcBlend = rt.SrcBlendAlpha = D3D11_BLEND_ONE;
  rt.DestBlend = rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
  rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
  rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
  check(device->CreateBlendState(&blendDesc, &blend_), "CreateBlendState");

  check(device->CreatePixelShader(g_rect_ps, sizeof(g_rect_ps), nullptr, &rectShader_), "CreatePixelShader (rect)");
  check(device->CreatePixelShader(g_texture_ps, sizeof(g_texture_ps), nullptr, &textureShader_), "CreatePixelShader (texture)");
  check(device->CreatePixelShader(g_video_ps, sizeof(g_video_ps), nullptr, &videoShader_), "CreatePixelShader (video)");
}

Compositor::~Compositor() = default;

void Compositor::begin() {
  ID3D11DeviceContext* context = gpu_.context();
  quad_->unbindTexture();  // a composição pode ter ficado ligada como textura no passo de saída
  ID3D11RenderTargetView* rtv = targetRtv_.Get();
  context->OMSetRenderTargets(1, &rtv, nullptr);
  const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width_), static_cast<float>(height_), 0, 1};
  context->RSSetViewports(1, &viewport);
  const float transparent[4] = {0, 0, 0, 0};
  context->ClearRenderTargetView(rtv, transparent);
  context->OMSetBlendState(blend_.Get(), nullptr, 0xFFFFFFFF);
  quad_->bind();
}

void Compositor::drawRect(const Placement& p, Color fill, float radius) {
  const FinalRect r = place(p, width_, height_);
  if (r.width <= 0 || r.height <= 0 || p.opacity <= 0 || fill.a <= 0) return;
  const float a = static_cast<float>(fill.a);
  const DrawConstants constants{
      {r.x, r.y, r.width, r.height},
      {static_cast<float>(width_), static_cast<float>(height_), radius * p.scale, p.opacity},
      {static_cast<float>(fill.r) * a, static_cast<float>(fill.g) * a, static_cast<float>(fill.b) * a, a},
  };
  quad_->draw(constants, rectShader_.Get(), nullptr);
}

void Compositor::drawEllipse(const Placement& p, Color fill) {
  const FinalRect r = place(p, width_, height_);
  if (r.width <= 0 || r.height <= 0 || p.opacity <= 0 || fill.a <= 0) return;
  const float a = static_cast<float>(fill.a);
  const DrawConstants constants{
      {r.x, r.y, r.width, r.height},
      {static_cast<float>(width_), static_cast<float>(height_), -1.0f, p.opacity},  // raio negativo: o shader desenha a elipse
      {static_cast<float>(fill.r) * a, static_cast<float>(fill.g) * a, static_cast<float>(fill.b) * a, a},
  };
  quad_->draw(constants, rectShader_.Get(), nullptr);
}

void Compositor::setClip(float x, float y, float width, float height) { quad_->setClip(x, y, x + width, y + height); }

void Compositor::clearClip() { quad_->clearClip(); }

void Compositor::drawTexture(const Placement& p, const Texture& texture) {
  const FinalRect r = place(p, width_, height_);
  if (r.width <= 0 || r.height <= 0 || p.opacity <= 0 || !texture.srv) return;
  const DrawConstants constants{
      {r.x, r.y, r.width, r.height},
      {static_cast<float>(width_), static_cast<float>(height_), 0, p.opacity},
      {0, 0, 0, 0},
  };
  quad_->draw(constants, textureShader_.Get(), texture.srv.Get());
}

void Compositor::drawVideo(const Placement& p, const Texture& frame, VideoMode mode, float usedU, float usedV) {
  const FinalRect r = place(p, width_, height_);
  if (r.width <= 0 || r.height <= 0 || p.opacity <= 0 || !frame.srv) return;
  const DrawConstants constants{
      {r.x, r.y, r.width, r.height},
      {static_cast<float>(width_), static_cast<float>(height_), 0, p.opacity},
      {usedU, usedV, static_cast<float>(static_cast<int>(mode)), 0},
  };
  quad_->draw(constants, videoShader_.Get(), frame.srv.Get());
}

void Compositor::end() {
  // Larga o alvo, para o resultado poder ser lido como textura.
  quad_->unbindTexture();
  gpu_.context()->OMSetRenderTargets(0, nullptr, nullptr);
}

}  // namespace smartcg
