#pragma once

#include <smartcg/core/scene.h>

#include <string>
#include <string_view>

namespace smartcg {

// Como um nó está num dado instante: o que as animações lhe fazem.
struct Pose {
  double opacity = 1, offsetX = 0, offsetY = 0, scale = 1;
  double clipLeft = 0, clipRight = 0, clipTop = 0, clipBottom = 0;  // fração escondida de cada lado, de 0 a 1
};

enum class SegmentKind { In, Hold, Out };

// Pose de um nó no instante `t` do segmento. As animações da cena inteira ("*") e as do nó combinam:
// opacidade e escala multiplicam, deslocamentos somam, e de cada recorte fica o maior. Não aloca memória.
// Esta versão só conta a entrada e a saída.
Pose poseOf(const Scene& scene, std::string_view nodeId, SegmentKind kind, double t);

// A mesma, mais o ciclo da cena (`scene.loop`) no instante `age` da camada: os segundos desde que foi tomada. O ciclo
// repete-se de `loop.duration` em `loop.duration` segundos e combina com a entrada e a saída da mesma maneira.
Pose poseOf(const Scene& scene, std::string_view nodeId, SegmentKind kind, double t, double age);

// Espaço entre duas cópias do texto que corre, em píxeis da cena.
inline constexpr double kMarqueeGap = 120;

// A distância (em píxeis da cena) ao fim da qual o texto que corre volta ao ponto de partida: o maior entre o texto e a
// janela (`maxWidth`), mais a folga.
double marqueeCycle(const Node& node, double textWidth);

// Quanto o texto que corre já andou para a esquerda no instante `age` (0 ou negativo). 0 se o nó não corre.
double marqueeShift(const Node& node, double textWidth, double age);

// O texto a mostrar: o valor do campo, se existir; senão o texto do nó.
std::string textOf(const Node& node, const FieldValues& fields);

}  // namespace smartcg
