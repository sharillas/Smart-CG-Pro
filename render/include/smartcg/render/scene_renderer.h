#pragma once

#include <smartcg/core/layers.h>
#include <smartcg/render/compositor.h>
#include <smartcg/render/layer_preparer.h>

#include <span>

namespace smartcg {

// Desenha as camadas na composição, só com o que já vem pronto em cada camada (LayerSlot::resources,
// feito por LayerPreparer). Não abre ficheiros nem desenha texto: isso é trabalho de quem prepara.
class SceneRenderer {
 public:
  SceneRenderer(GpuDevice& gpu, int width, int height);

  // Desenha todas as camadas ocupadas, da 1 à última. Não aloca memória.
  // Uma camada sem recursos, ou com recursos que não são desta cena, não é desenhada.
  // Uma cena com resolução diferente da composição é ajustada inteira ao quadro, sem deformar, centrada.
  void render(std::span<const LayerSlot> slots);

  Compositor& compositor() { return compositor_; }

 private:
  Compositor compositor_;
};

}  // namespace smartcg
