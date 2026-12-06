#pragma once

#include <smartcg/core/scene.h>
#include <smartcg/render/gpu_device.h>
#include <smartcg/render/texture.h>

#include <memory>
#include <string>
#include <string_view>

namespace smartcg {

struct TextStyle {
  std::wstring family = L"Arial";
  float size = 48;  // em píxeis
  int weight = 400;
  Color color{1, 1, 1, 1};
  TextAlign align = TextAlign::Left;
};

// O texto desenhado numa textura. (originX, originY) é onde fica, dentro da textura, o ponto (x, y) do nó:
// à esquerda é o canto superior esquerdo do texto; ao centro, o meio; à direita, a margem direita.
struct TextTexture {
  Texture texture;
  float originX = 0, originY = 0;
};

// Desenha texto com DirectWrite e Direct2D, com anti-aliasing em tons de cinzento.
class TextRenderer {
 public:
  explicit TextRenderer(GpuDevice& gpu);  // lança std::runtime_error
  ~TextRenderer();
  TextRenderer(const TextRenderer&) = delete;
  TextRenderer& operator=(const TextRenderer&) = delete;

  // Textura BGRA premultiplied. Nunca maior do que kMaxSide; o texto que não couber é cortado.
  // Uma fonte que não exista é trocada pela fonte por omissão do sistema.
  TextTexture render(std::wstring_view text, const TextStyle& style);

  static constexpr int kMaxSide = 8192;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// UTF-8 → UTF-16. Bytes inválidos passam a U+FFFD.
std::wstring widen(std::string_view utf8);

}  // namespace smartcg
