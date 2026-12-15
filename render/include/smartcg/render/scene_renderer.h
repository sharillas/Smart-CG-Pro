#pragma once

#include <smartcg/core/layers.h>
#include <smartcg/render/compositor.h>
#include <smartcg/render/layer_preparer.h>

#include <span>
#include <string>
#include <vector>

namespace smartcg {

// Desenha as camadas na composição, só com o que já vem pronto em cada camada (LayerSlot::resources,
// feito por LayerPreparer). Não abre ficheiros nem desenha texto: isso é trabalho de quem prepara.
class SceneRenderer {
 public:
  SceneRenderer(GpuDevice& gpu, int width, int height);

  // Desenha todas as camadas ocupadas, da 1 à última. Não aloca memória.
  // Uma camada sem recursos, ou com recursos que não são desta cena, não é desenhada; um nó invisível também não.
  // Uma cena com resolução diferente da composição é ajustada inteira ao quadro, sem deformar, centrada.
  void render(std::span<const LayerSlot> slots);

  Compositor& compositor() { return compositor_; }

 private:
  GpuDevice& gpu_;
  Compositor compositor_;
};

// Onde um nó fica desenhado em permanência, em coordenadas da cena: é a caixa que o editor mostra à volta dele.
struct NodeBox {
  std::string id;
  double x = 0, y = 0, width = 0, height = 0;
};

// A caixa de cada nó, pela ordem da cena. Um texto tem a largura do que foi desenhado (já apertado a maxWidth);
// uma imagem sem medidas tem as do ficheiro. Vazio se `prepared` não for desta cena.
std::vector<NodeBox> nodeBoxes(const Scene& scene, const PreparedLayer& prepared);

}  // namespace smartcg
