#pragma once

#include <smartcg/core/track.h>

#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

struct SceneError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Cor com componentes de 0 a 1, não premultiplied.
struct Color {
  double r, g, b, a;
};

// "#RRGGBB" ou "#RRGGBBAA"; lança SceneError.
Color parseColor(std::string_view hex);

enum class NodeKind { Rect, Image, Text, Ellipse, Video };
// O que um vídeo sem loop faz ao chegar ao fim: fica no último frame ou desaparece.
enum class VideoEnd { Hold, Hide };
enum class TextAlign { Left, Center, Right };

struct Node {
  std::string id;
  std::string name;     // o nome que o editor mostra; o motor não o usa
  bool visible = true;  // um nó invisível fica na cena mas não é desenhado
  NodeKind kind = NodeKind::Rect;
  double x = 0, y = 0, width = 0, height = 0, opacity = 1;

  // Rect e Ellipse
  Color fill{0, 0, 0, 1};
  double radius = 0;

  // Image: caminho relativo à pasta da cena
  std::string file;

  // Video: `file` é um .mov HAP, uma pasta de imagens ou um ficheiro de uma sequência (caminho relativo à pasta da cena)
  bool loop = false;
  VideoEnd end = VideoEnd::Hold;
  double volume = 1;  // 0 a 1
  double fps = 25;    // só conta nas sequências de imagens; um .mov traz a sua cadência
  std::string audio;  // o WAV do vídeo, relativo à pasta da cena; vazio: procura-se <vídeo>.wav ao lado

  // Text
  std::string text, field, fontFamily = "Arial";
  double fontSize = 48;
  int fontWeight = 400;
  Color color{1, 1, 1, 1};
  TextAlign align = TextAlign::Left;
  double maxWidth = 0;  // se o texto for mais largo aperta-se na horizontal até caber; 0: sem limite
  // Com maxWidth, o texto corre dentro dessa janela, da direita para a esquerda, a esta velocidade (píxeis da cena por
  // segundo) e sem se apertar; 0: parado. Só conta num texto com maxWidth.
  double marquee = 0;
};

// Os recortes são a fração (0 a 1) do nó escondida desse lado: animá-los "revela" o nó.
enum class Property { Opacity, OffsetX, OffsetY, Scale, ClipLeft, ClipRight, ClipTop, ClipBottom };

// Animação de uma propriedade de um nó. O nó "*" é a cena inteira.
struct TrackBinding {
  std::string node;
  Property property = Property::Opacity;
  Track track;
};

struct Segment {
  double duration = 0;
  std::vector<TrackBinding> tracks;
};

struct Field {
  std::string id, title, type, defaultValue;  // type: "text"
};

struct Scene {
  std::string id, name;
  int width = 1920, height = 1080, defaultLayer = 10;
  std::vector<Field> fields;
  std::vector<Node> nodes;
  Segment in, out;
  Segment loop;  // o ciclo: repete-se de `duration` em `duration` segundos enquanto o grafismo está no ar (entrada, permanência e saída)
};

using FieldValues = std::map<std::string, std::string>;

}  // namespace smartcg
