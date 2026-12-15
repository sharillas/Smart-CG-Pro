#pragma once

#include <smartcg/core/color.h>
#include <smartcg/render/gpu_device.h>

#include <memory>
#include <string_view>

namespace smartcg {

class QuadDrawer;

// O que uma saída mostra da composição.
enum class OutputContent {
  Fill,             // a cor premultiplied sobre preto
  FillStraight,     // a cor sem premultiplicar (cor ÷ alfa); preto onde o alfa é 0
  Key,              // o alfa em tons de cinzento
  Preview,          // a composição sobre xadrez, para conferir
  FillKey,          // cor premultiplied e alfa no mesmo frame, para o keyer de uma placa SDI
  FillKeyStraight,  // cor sem premultiplicar e alfa no mesmo frame
};

// "fill" "fill-straight" "key" "preview" "fill+key" "fill+key-straight"; lança std::invalid_argument
OutputContent contentFromName(std::string_view name);
std::string_view nameOf(OutputContent content);

// A norma e a gama do sinal de uma saída (ver docs/DESENHO-FASE-8.md). Por omissão o sinal passa como está.
struct OutputColor {
  ColorSpace space = ColorSpace::Rec709;
  SignalRange range = SignalRange::Full;
  friend bool operator==(const OutputColor&, const OutputColor&) = default;
};

// O último passo antes de uma saída: converte a composição para o sinal pedido.
class OutputPass {
 public:
  explicit OutputPass(GpuDevice& gpu);
  ~OutputPass();
  OutputPass(const OutputPass&) = delete;
  OutputPass& operator=(const OutputPass&) = delete;

  // Desenha `composite` em `target` (BGRA de 8 bits), ajustado ao tamanho do alvo sem deformar,
  // com barras pretas se sobrar (transparentes nos conteúdos com alfa). Não aloca memória.
  // A antevisão não leva norma de cor. O key leva só a gama.
  void render(ID3D11ShaderResourceView* composite, ID3D11RenderTargetView* target, int targetWidth, int targetHeight, OutputContent content,
              OutputColor color = {});

  // Para os monitores: a composição sobre `background` (vídeo de uma entrada, BGRA opaco, ajustado ao mesmo retângulo), em vez
  // de sobre o xadrez. Sai opaco e sem conversão de cor.
  void renderOverVideo(ID3D11ShaderResourceView* composite, ID3D11ShaderResourceView* background, ID3D11RenderTargetView* target, int targetWidth,
                       int targetHeight);

 private:
  void draw(ID3D11ShaderResourceView* composite, ID3D11ShaderResourceView* background, ID3D11RenderTargetView* target, int targetWidth,
            int targetHeight, OutputContent content, OutputColor color);

  GpuDevice& gpu_;
  std::unique_ptr<QuadDrawer> quad_;
  Microsoft::WRL::ComPtr<ID3D11PixelShader> shader_;
  Microsoft::WRL::ComPtr<ID3D11BlendState> opaque_;
};

}  // namespace smartcg
