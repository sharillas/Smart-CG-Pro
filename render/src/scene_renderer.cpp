#include <smartcg/render/scene_renderer.h>

#include <smartcg/core/pose.h>

#include <algorithm>

namespace smartcg {

namespace {

struct Box {
  double x, y, width, height;
};

// A caixa do nó em coordenadas da cena, sem animação. É a mesma conta para desenhar e para o editor.
Box boxOf(const Node& node, const PreparedLayer::Item& item) {
  Box box{node.x, node.y, node.width, node.height};
  if (node.kind == NodeKind::Text) {
    // Um texto mais largo do que maxWidth aperta-se na horizontal; a origem (que depende do alinhamento) acompanha.
    const double drawn = item.texture.width;
    if (node.marquee > 0 && node.maxWidth > 0) {
      // Um texto que corre não se aperta: a caixa é a janela por onde passa, que começa onde o alinhamento a põe.
      box.x = node.x - (node.align == TextAlign::Center ? node.maxWidth * 0.5 : node.align == TextAlign::Right ? node.maxWidth : 0.0);
      box.y -= item.originY;
      box.width = node.maxWidth;
      box.height = item.texture.height;
      return box;
    }
    const double squeeze = node.maxWidth > 0 && drawn > node.maxWidth ? node.maxWidth / drawn : 1.0;
    box.x -= item.originX * squeeze;
    box.y -= item.originY;
    box.width = drawn * squeeze;
    box.height = item.texture.height;
  } else if (node.kind == NodeKind::Video) {
    if (item.video) {
      if (box.width <= 0) box.width = item.video->width();
      if (box.height <= 0) box.height = item.video->height();
    }
  } else if (node.kind == NodeKind::Image) {
    if (box.width <= 0) box.width = item.texture.width;
    if (box.height <= 0) box.height = item.texture.height;
  }
  return box;
}

}  // namespace

SceneRenderer::SceneRenderer(GpuDevice& gpu, int width, int height) : gpu_(gpu), compositor_(gpu, width, height) {}

void SceneRenderer::render(std::span<const LayerSlot> slots) {
  compositor_.begin();
  const double targetWidth = compositor_.width(), targetHeight = compositor_.height();

  for (const LayerSlot& slot : slots) {
    if (slot.state == LayerState::Empty || !slot.scene || slot.layer < 1) continue;
    const Scene& scene = *slot.scene;
    const auto* prepared = dynamic_cast<const PreparedLayer*>(slot.resources.get());
    if (!prepared || prepared->scene.get() != slot.scene.get() || prepared->items.size() != scene.nodes.size()) continue;  // não preparada
    const SegmentKind kind = slot.state == LayerState::In ? SegmentKind::In : slot.state == LayerState::Out ? SegmentKind::Out : SegmentKind::Hold;

    // Ajuste da cena inteira ao quadro, sem deformar, centrada.
    const double fit = std::min(targetWidth / scene.width, targetHeight / scene.height);
    const double fitX = (targetWidth - scene.width * fit) * 0.5, fitY = (targetHeight - scene.height * fit) * 0.5;
    const double centerX = scene.width * 0.5, centerY = scene.height * 0.5;

    for (std::size_t i = 0; i < scene.nodes.size(); i++) {
      const Node& node = scene.nodes[i];
      if (!node.visible) continue;
      const PreparedLayer::Item& item = prepared->items[i];
      const Pose pose = poseOf(scene, node.id, kind, slot.t, slot.age);
      const double opacity = node.opacity * pose.opacity;
      if (opacity <= 0) continue;
      const Box box = boxOf(node, item);

      // Animação em coordenadas da cena (escala em torno do centro da cena), depois o ajuste ao quadro.
      const double sceneX = centerX + (box.x - centerX) * pose.scale + pose.offsetX;
      const double sceneY = centerY + (box.y - centerY) * pose.scale + pose.offsetY;
      const double scale = pose.scale * fit;
      const Placement placement{static_cast<float>(fitX + sceneX * fit), static_cast<float>(fitY + sceneY * fit),
                                static_cast<float>(box.width * scale), static_cast<float>(box.height * scale), static_cast<float>(opacity)};

      // Um texto que corre desenha-se duas vezes (o fim de uma cópia e o princípio da seguinte) dentro da janela, que é a
      // sua caixa: os recortes da pose escondem frações da janela, e nada do texto passa dela.
      const bool running = node.kind == NodeKind::Text && node.marquee > 0 && node.maxWidth > 0;

      // Os recortes escondem uma fração do nó de cada lado: é o que faz as animações de revelar.
      const bool clipped = running || pose.clipLeft > 0 || pose.clipRight > 0 || pose.clipTop > 0 || pose.clipBottom > 0;
      if (clipped) {
        const float keptWidth = placement.width * static_cast<float>(1.0 - pose.clipLeft - pose.clipRight);
        const float keptHeight = placement.height * static_cast<float>(1.0 - pose.clipTop - pose.clipBottom);
        if (keptWidth <= 0 || keptHeight <= 0) continue;  // escondido por inteiro
        compositor_.setClip(placement.x + placement.width * static_cast<float>(pose.clipLeft),
                            placement.y + placement.height * static_cast<float>(pose.clipTop), keptWidth, keptHeight);
      }
      if (running) {
        const double textWidth = item.texture.width;
        const double cycle = marqueeCycle(node, textWidth);
        const double shift = marqueeShift(node, textWidth, slot.age);
        const double left = box.x - item.originX + shift;  // a origem do texto (alinhado à esquerda) fica no início da janela
        for (int copy = 0; copy < 2; copy++) {
          const double x = left + copy * cycle;
          if (x >= box.x + box.width || x + textWidth <= box.x) continue;  // fora da janela
          const Placement drawn{static_cast<float>(fitX + (centerX + (x - centerX) * pose.scale + pose.offsetX) * fit), placement.y,
                                static_cast<float>(textWidth * scale), static_cast<float>(box.height * scale), static_cast<float>(opacity)};
          compositor_.drawTexture(drawn, item.texture);
        }
      } else if (node.kind == NodeKind::Rect) compositor_.drawRect(placement, node.fill, static_cast<float>(node.radius * scale));
      else if (node.kind == NodeKind::Ellipse) compositor_.drawEllipse(placement, node.fill);
      else if (node.kind == NodeKind::Video) {
        // O frame vem do tempo da camada (os frames de saída que já passaram), nunca do relógio da parede.
        if (item.video && item.video->show(gpu_, slot.age, node.loop, node.end))
          compositor_.drawVideo(placement, item.video->texture(), item.video->mode(), item.video->usedU(), item.video->usedV());
      } else compositor_.drawTexture(placement, item.texture);
      if (clipped) compositor_.clearClip();
    }
  }
  compositor_.end();
}

std::vector<NodeBox> nodeBoxes(const Scene& scene, const PreparedLayer& prepared) {
  std::vector<NodeBox> boxes;
  if (prepared.scene.get() != &scene || prepared.items.size() != scene.nodes.size()) return boxes;
  boxes.reserve(scene.nodes.size());
  for (std::size_t i = 0; i < scene.nodes.size(); i++) {
    const Box box = boxOf(scene.nodes[i], prepared.items[i]);
    boxes.push_back({scene.nodes[i].id, box.x, box.y, box.width, box.height});
  }
  return boxes;
}

}  // namespace smartcg
