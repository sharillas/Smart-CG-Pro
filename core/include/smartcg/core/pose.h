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
Pose poseOf(const Scene& scene, std::string_view nodeId, SegmentKind kind, double t);

// O texto a mostrar: o valor do campo, se existir; senão o texto do nó.
std::string textOf(const Node& node, const FieldValues& fields);

}  // namespace smartcg
