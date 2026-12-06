#pragma once

#include <smartcg/core/layers.h>
#include <smartcg/render/compositor.h>
#include <smartcg/render/image_loader.h>
#include <smartcg/render/text_renderer.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace smartcg {

// Desenha as camadas na composição. O trabalho pesado (abrir imagens, desenhar textos) faz-se em `prepare`,
// uma vez por mudança; `render` só usa o que já está pronto.
class SceneRenderer {
 public:
  SceneRenderer(GpuDevice& gpu, int width, int height);

  // Carrega as imagens e desenha os textos da camada. Chamar quando a revisão da camada muda.
  // Pode alocar e lançar (ImageError, std::runtime_error); se lançar, o que estava preparado mantém-se.
  void prepare(const LayerSlot& slot, const std::filesystem::path& sceneDir);
  void forget(int layer);

  // Desenha todas as camadas ocupadas, da 1 à última. Não aloca memória.
  // Uma camada que não foi preparada para a sua revisão atual não é desenhada.
  // Uma cena com resolução diferente da composição é ajustada inteira ao quadro, sem deformar, centrada.
  void render(std::span<const LayerSlot> slots);

  Compositor& compositor() { return compositor_; }

 private:
  // O que um nó precisa para ser desenhado; um por nó da cena, pela mesma ordem.
  struct Item {
    Texture texture;
    float originX = 0, originY = 0;
    std::string text;  // o texto desenhado, para o reaproveitar se não mudar
  };
  struct LayerCache {
    std::uint64_t revision = 0;
    std::shared_ptr<const Scene> scene;
    std::vector<Item> items;
    std::map<std::string, Texture> images;  // por ficheiro
  };

  GpuDevice& gpu_;
  Compositor compositor_;
  TextRenderer text_;
  std::vector<LayerCache> layers_;
};

}  // namespace smartcg
