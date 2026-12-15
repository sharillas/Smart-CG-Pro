#pragma once

#include <smartcg/core/media.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

namespace smartcg {

// Os ficheiros de uma sequência de imagens, por ordem natural (frame_2 antes de frame_10). `path` é a pasta da sequência
// ou um dos seus ficheiros (ficam os que têm o mesmo nome antes do número e a mesma extensão). Só PNG e TGA.
std::vector<std::filesystem::path> listSequence(const std::filesystem::path& path);

// Uma fonte de frames de vídeo: um MOV HAP ou uma sequência de imagens.
class IVideoSource {
 public:
  virtual ~IVideoSource() = default;
  virtual int width() const = 0;
  virtual int height() const = 0;
  virtual double fps() const = 0;
  virtual std::int64_t frameCount() const = 0;
  // O frame `index`, de 0 a frameCount()-1. Pode ser chamado de vários fios. Lança MediaError.
  virtual VideoFrame frame(std::int64_t index) const = 0;
};

// Descodifica um ficheiro de imagem que o núcleo não sabe ler (o PNG, por exemplo). Devolve falso se também não sabe.
using ImageDecoder = std::function<bool(const std::filesystem::path&, VideoFrame&)>;

// O frame a mostrar `age` segundos depois de a camada ser tomada (o relógio é o das frames de saída, nunca o do
// relógio da parede). Com loop dá a volta; sem loop, depois do último frame fica nele (`holdLast`) ou devolve -1,
// que quer dizer "não desenhar". Também -1 se não houver frames ou a cadência for inválida.
std::int64_t videoFrameAt(double age, double fps, std::int64_t frameCount, bool loop, bool holdLast);

// Abre um vídeo: uma pasta ou um ficheiro .png/.tga (sequência, à cadência `sequenceFps`) ou um .mov HAP.
// Lança MediaError, dizendo porquê (por exemplo, que um .mov ProRes tem de ser importado primeiro).
std::unique_ptr<IVideoSource> openVideoSource(const std::filesystem::path& path, double sequenceFps, const ImageDecoder& decoder);

}  // namespace smartcg
