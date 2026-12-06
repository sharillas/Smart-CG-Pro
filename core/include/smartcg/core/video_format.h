#pragma once

#include <smartcg/core/time.h>

#include <span>
#include <string_view>

namespace smartcg {

// Um formato de vídeo de saída.
struct VideoFormat {
  std::string_view id;  // "1080i50"
  int width, height;
  FrameRate tick;       // a cadência dos passos do motor: frames em progressivo, campos em entrelaçado
  bool interlaced;      // dois passos fazem um frame: o primeiro dá as linhas pares, o segundo as ímpares
};

std::span<const VideoFormat> videoFormats();
const VideoFormat* findVideoFormat(std::string_view id);  // nullptr se não existir

}  // namespace smartcg
