#include <smartcg/render/output_pass.h>

#include <algorithm>
#include <stdexcept>
#include <string>

#include "quad_drawer.h"
#include "shaders/output_ps.h"
#include "win_util.h"

namespace smartcg {

OutputContent contentFromName(std::string_view name) {
  if (name == "fill") return OutputContent::Fill;
  if (name == "fill-straight") return OutputContent::FillStraight;
  if (name == "key") return OutputContent::Key;
  if (name == "preview") return OutputContent::Preview;
  if (name == "fill+key") return OutputContent::FillKey;
  if (name == "fill+key-straight") return OutputContent::FillKeyStraight;
  throw std::invalid_argument("conteúdo de saída desconhecido \"" + std::string(name) +
                              "\": use fill, fill-straight, key, preview, fill+key ou fill+key-straight");
}

std::string_view nameOf(OutputContent content) {
  switch (content) {
    case OutputContent::Fill:
      return "fill";
    case OutputContent::FillStraight:
      return "fill-straight";
    case OutputContent::Key:
      return "key";
    case OutputContent::Preview:
      return "preview";
    case OutputContent::FillKey:
      return "fill+key";
    case OutputContent::FillKeyStraight:
      return "fill+key-straight";
  }
  return "fill";
}

OutputPass::OutputPass(GpuDevice& gpu) : gpu_(gpu), quad_(std::make_unique<QuadDrawer>(gpu)) {
  check(gpu_.device()->CreatePixelShader(g_output_ps, sizeof(g_output_ps), nullptr, &shader_), "CreatePixelShader (saída)");
  D3D11_BLEND_DESC blendDesc{};
  blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;  // sem mistura: o shader escreve o píxel final
  check(gpu_.device()->CreateBlendState(&blendDesc, &opaque_), "CreateBlendState (saída)");
}

OutputPass::~OutputPass() = default;

void OutputPass::render(ID3D11ShaderResourceView* composite, ID3D11RenderTargetView* target, int targetWidth, int targetHeight,
                        OutputContent content, OutputColor color) {
  draw(composite, nullptr, target, targetWidth, targetHeight, content, color);
}

void OutputPass::renderOverVideo(ID3D11ShaderResourceView* composite, ID3D11ShaderResourceView* background, ID3D11RenderTargetView* target,
                                 int targetWidth, int targetHeight) {
  draw(composite, background, target, targetWidth, targetHeight, OutputContent::Preview, {});
}

void OutputPass::draw(ID3D11ShaderResourceView* composite, ID3D11ShaderResourceView* background, ID3D11RenderTargetView* target, int targetWidth,
                      int targetHeight, OutputContent content, OutputColor color) {
  if (!target || targetWidth <= 0 || targetHeight <= 0) return;
  ID3D11DeviceContext* context = gpu_.context();

  context->OMSetRenderTargets(1, &target, nullptr);
  const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(targetWidth), static_cast<float>(targetHeight), 0, 1};
  context->RSSetViewports(1, &viewport);
  // Onde a composição não chega: preto opaco; nos conteúdos com alfa, transparente (o keyer não deve tapar nada aí).
  const bool withAlpha = content == OutputContent::FillKey || content == OutputContent::FillKeyStraight;
  const float background[4] = {0, 0, 0, withAlpha ? 0.0f : 1.0f};
  context->ClearRenderTargetView(target, background);
  if (!composite) {
    context->OMSetRenderTargets(0, nullptr, nullptr);
    return;
  }

  // Tamanho da composição, para a ajustar ao alvo sem deformar.
  Microsoft::WRL::ComPtr<ID3D11Resource> resource;
  composite->GetResource(&resource);
  D3D11_TEXTURE2D_DESC desc{};
  static_cast<ID3D11Texture2D*>(resource.Get())->GetDesc(&desc);
  const float sourceWidth = static_cast<float>(desc.Width), sourceHeight = static_cast<float>(desc.Height);
  const float fit = std::min(static_cast<float>(targetWidth) / sourceWidth, static_cast<float>(targetHeight) / sourceHeight);
  const float width = sourceWidth * fit, height = sourceHeight * fit;

  const DrawConstants constants{
      {(static_cast<float>(targetWidth) - width) * 0.5f, (static_cast<float>(targetHeight) - height) * 0.5f, width, height},
      {static_cast<float>(targetWidth), static_cast<float>(targetHeight), background ? 6.0f : static_cast<float>(static_cast<int>(content)), 0},
      {48.0f * width / 1920.0f, static_cast<float>(static_cast<int>(color.space)), static_cast<float>(static_cast<int>(color.range)),
       0},  // o xadrez acompanha o tamanho: 48 px num quadro de 1920; depois a norma de cor e a gama
  };
  context->OMSetBlendState(opaque_.Get(), nullptr, 0xFFFFFFFF);
  quad_->bind();
  quad_->draw(constants, shader_.Get(), composite, background);
  quad_->unbindTexture();
  context->OMSetRenderTargets(0, nullptr, nullptr);
}

}  // namespace smartcg
