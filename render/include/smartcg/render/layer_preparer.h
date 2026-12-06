#pragma once

#include <smartcg/core/layers.h>
#include <smartcg/render/image_loader.h>
#include <smartcg/render/text_rasterizer.h>
#include <smartcg/render/texture.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace smartcg {

// Tudo o que uma camada precisa para ser desenhada, já na gráfica. Depois de criado nunca muda.
struct PreparedLayer : LayerResources {
  // O que um nó precisa; um por nó da cena, pela mesma ordem. Um retângulo não tem textura.
  struct Item {
    Texture texture;
    float originX = 0, originY = 0;
    std::string text;  // o texto desenhado, para o reaproveitar se não mudar
  };
  std::shared_ptr<const Scene> scene;
  std::vector<Item> items;
  std::map<std::string, Texture> images;  // por ficheiro
};

// Faz o trabalho pesado de pôr uma cena pronta a desenhar: abre as imagens e desenha os textos.
// Trabalha fora do fio de render (não usa o contexto imediato da gráfica). Usar sempre do mesmo fio.
class LayerPreparer {
 public:
  explicit LayerPreparer(GpuDevice& gpu);  // lança std::runtime_error

  // `previous` (ou nullptr) é o que a camada tinha: se a cena for a mesma, as texturas que não mudam são reaproveitadas.
  // Lança ImageError ou std::runtime_error; nesse caso não fica nada a meio.
  std::shared_ptr<const PreparedLayer> prepare(std::shared_ptr<const Scene> scene, const FieldValues& fields,
                                               const std::filesystem::path& sceneDir, const PreparedLayer* previous);

 private:
  GpuDevice& gpu_;
  TextRasterizer text_;
};

}  // namespace smartcg
