#pragma once
#include <cstdint>

#include <smartcg/core/layers.h>
#include <smartcg/render/image_loader.h>
#include <smartcg/render/text_rasterizer.h>
#include <smartcg/render/texture.h>
#include <smartcg/render/video_playback.h>

#include <filesystem>
#include <functional>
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
    std::shared_ptr<VideoPlayback> video;  // só num nó de vídeo; partilhado entre versões da cena que o mantêm
  };
  std::shared_ptr<const Scene> scene;
  std::vector<Item> items;
  std::map<std::string, Texture> images;  // por ficheiro; um vetorial, por ficheiro e tamanho ("logo.svg@400x120")

  // De onde vieram as imagens e como estavam os ficheiros: é o que deixa reaproveitá-las noutra versão da cena.
  struct FileStamp {
    std::filesystem::file_time_type time{};
    std::uintmax_t size = 0;
    bool operator==(const FileStamp&) const = default;
  };
  std::filesystem::path dir;
  std::map<std::string, FileStamp> stamps;
};

// Faz o trabalho pesado de pôr uma cena pronta a desenhar: abre as imagens e desenha os textos.
// Trabalha fora do fio de render (não usa o contexto imediato da gráfica). Usar sempre do mesmo fio.
class LayerPreparer {
 public:
  explicit LayerPreparer(GpuDevice& gpu);  // lança std::runtime_error

  // Como se abre uma imagem vetorial (um ficheiro .svg): recebe o ficheiro e o tamanho, em píxeis, a que vai
  // ser mostrada (0 × 0: o tamanho que o ficheiro disser) e devolve os píxeis; lança ImageError.
  // Sem leitor, uma cena com um SVG é recusada. O render não sabe ler SVG: quem o usa dá-lhe o leitor.
  using VectorDecoder = std::function<ImagePixels(const std::filesystem::path& file, int width, int height)>;
  void setVectorDecoder(VectorDecoder decoder) { vectorDecoder_ = std::move(decoder); }
  // O tamanho da saída. Um vetorial com largura e altura na cena é desenhado já no tamanho a que vai aparecer
  // na saída, para ficar nítido em qualquer resolução. Sem isto, desenha-se no tamanho que tem na cena.
  void setOutputSize(int width, int height) {
    outputWidth_ = width;
    outputHeight_ = height;
  }

  // `previous` (ou nullptr) é o que a camada tinha: as texturas que não mudam são reaproveitadas.
  // Se a cena for a mesma, um texto igual e todas as imagens. Se for outra versão da cena na mesma pasta (é o
  // caso do editor, que manda a cena inteira a cada alteração), os textos iguais com a mesma letra e as
  // imagens cujo ficheiro não mudou.
  // Lança ImageError ou std::runtime_error; nesse caso não fica nada a meio.
  std::shared_ptr<const PreparedLayer> prepare(std::shared_ptr<const Scene> scene, const FieldValues& fields,
                                               const std::filesystem::path& sceneDir, const PreparedLayer* previous);

 private:
  GpuDevice& gpu_;
  TextRasterizer text_;
  VectorDecoder vectorDecoder_;
  int outputWidth_ = 0, outputHeight_ = 0;
};

// É um ficheiro vetorial (.svg, sem distinguir maiúsculas)?
bool isVectorImage(const std::string& file);

}  // namespace smartcg
