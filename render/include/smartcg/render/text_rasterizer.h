#pragma once

#include <smartcg/core/scene.h>
#include <smartcg/render/strings.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

struct TextStyle {
  std::wstring family = L"Arial";
  float size = 48;  // em píxeis
  int weight = 400;
  Color color{1, 1, 1, 1};
  TextAlign align = TextAlign::Left;
};

// O texto desenhado, em memória: BGRA premultiplied, linha a linha, sem enchimento.
// (originX, originY) é onde fica, dentro da imagem, o ponto (x, y) do nó: à esquerda é o canto superior
// esquerdo do texto; ao centro, o meio; à direita, a margem direita.
struct TextPixels {
  std::vector<std::uint8_t> bgra;
  int width = 0, height = 0;
  float originX = 0, originY = 0;
};

// Desenha texto com DirectWrite e Direct2D por software, com anti-aliasing em tons de cinzento.
// Não usa a placa gráfica: pode trabalhar fora do fio de render. Usar sempre do fio que o criou.
class TextRasterizer {
 public:
  TextRasterizer();  // lança std::runtime_error
  ~TextRasterizer();
  TextRasterizer(const TextRasterizer&) = delete;
  TextRasterizer& operator=(const TextRasterizer&) = delete;

  // Nunca maior do que kMaxSide; o texto que não couber é cortado.
  // Uma fonte que não exista é trocada pela fonte por omissão do sistema.
  TextPixels rasterize(std::wstring_view text, const TextStyle& style);

  static constexpr int kMaxSide = 8192;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
