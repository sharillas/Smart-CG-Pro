#pragma once

#include <cstdint>
#include <stdexcept>
#include <vector>

namespace smartcg {

// Um ficheiro de vídeo, de imagem ou de áudio que não se consegue ler, com a razão em português.
struct MediaError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

enum class PixelFormat {
  Bgra8,      // 4 bytes por píxel, ordem B, G, R, A
  Dxt1,       // blocos de 4x4 em 8 bytes (BC1)
  Dxt5,       // blocos de 4x4 em 16 bytes (BC3), com alfa
  YcocgDxt5,  // o mesmo, com a cor em YCoCg escalado (HAP Q): precisa de converter no desenho
};

// Um frame de vídeo já descodificado, pronto a enviar à placa gráfica.
struct VideoFrame {
  PixelFormat format = PixelFormat::Bgra8;
  int width = 0, height = 0;             // o tamanho a mostrar
  int codedWidth = 0, codedHeight = 0;   // o tamanho dos dados: nos formatos de blocos, múltiplo de 4
  bool straightAlpha = true;             // o alfa não está multiplicado pela cor
  std::vector<std::uint8_t> data;
};

// Quantos bytes tem um frame com este formato e este tamanho de dados.
std::size_t frameBytes(PixelFormat format, int codedWidth, int codedHeight);

}  // namespace smartcg
