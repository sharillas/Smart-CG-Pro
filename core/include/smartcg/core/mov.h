#pragma once

#include <smartcg/core/media.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace smartcg {

// A pista de vídeo de um ficheiro MOV: onde está cada amostra, sem ler o resto do ficheiro. Só cadência constante.
class MovVideo {
 public:
  // Lança MediaError se o ficheiro não existir, não for um MOV ou não tiver pista de vídeo.
  static MovVideo open(const std::filesystem::path& file);

  const std::string& codec() const { return codec_; }  // o código de quatro letras: "Hap1", "Hap5", "HapY", "apch"...
  int width() const { return width_; }
  int height() const { return height_; }
  double fps() const { return fps_; }
  std::int64_t frameCount() const { return static_cast<std::int64_t>(samples_.size()); }

  // Os bytes da amostra `index` (de 0 a frameCount()-1). Pode ser chamado de vários fios.
  std::vector<std::uint8_t> readSample(std::int64_t index) const;

 private:
  struct Sample {
    std::uint64_t offset;
    std::uint32_t size;
  };
  std::filesystem::path file_;
  std::string codec_;
  int width_ = 0, height_ = 0;
  double fps_ = 25;
  std::vector<Sample> samples_;
};

}  // namespace smartcg
