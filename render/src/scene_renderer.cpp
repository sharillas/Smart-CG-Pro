#include <smartcg/render/scene_renderer.h>

#include <smartcg/core/pose.h>

#include <algorithm>

namespace smartcg {

SceneRenderer::SceneRenderer(GpuDevice& gpu, int width, int height) : compositor_(gpu, width, height) {}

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
      const PreparedLayer::Item& item = prepared->items[i];
      const Pose pose = poseOf(scene, node.id, kind, slot.t);
      const double opacity = node.opacity * pose.opacity;
      if (opacity <= 0) continue;

      double x = node.x, y = node.y, width = node.width, height = node.height;
      if (node.kind == NodeKind::Text) {
        x -= item.originX;
        y -= item.originY;
        width = item.texture.width;
        height = item.texture.height;
      } else if (node.kind == NodeKind::Image) {
        if (width <= 0) width = item.texture.width;
        if (height <= 0) height = item.texture.height;
      }

      // Animação em coordenadas da cena (escala em torno do centro da cena), depois o ajuste ao quadro.
      const double sceneX = centerX + (x - centerX) * pose.scale + pose.offsetX;
      const double sceneY = centerY + (y - centerY) * pose.scale + pose.offsetY;
      const double scale = pose.scale * fit;
      const Placement placement{static_cast<float>(fitX + sceneX * fit), static_cast<float>(fitY + sceneY * fit),
                                static_cast<float>(width * scale), static_cast<float>(height * scale), static_cast<float>(opacity)};

      if (node.kind == NodeKind::Rect) compositor_.drawRect(placement, node.fill, static_cast<float>(node.radius * scale));
      else compositor_.drawTexture(placement, item.texture);
    }
  }
  compositor_.end();
}

}  // namespace smartcg
