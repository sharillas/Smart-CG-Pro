#include <smartcg/render/scene_renderer.h>

#include <smartcg/core/pose.h>

#include <algorithm>

namespace smartcg {

SceneRenderer::SceneRenderer(GpuDevice& gpu, int width, int height) : gpu_(gpu), compositor_(gpu, width, height), text_(gpu), layers_(64) {
  // O primeiro texto custa mais (o Windows carrega as fontes e prepara o Direct2D). Paga-se esse custo
  // aqui, no arranque, para o primeiro grafismo a ir para o ar não atrasar um frame.
  (void)text_.render(L"Smart CG Pro", TextStyle{});
}

void SceneRenderer::prepare(const LayerSlot& slot, const std::filesystem::path& sceneDir) {
  if (slot.layer < 1) return;
  if (!slot.scene) {
    forget(slot.layer);
    return;
  }
  const auto index = static_cast<std::size_t>(slot.layer - 1);
  if (index >= layers_.size()) layers_.resize(index + 1);
  LayerCache& cache = layers_[index];
  const Scene& scene = *slot.scene;
  const bool sameScene = cache.scene.get() == slot.scene.get() && cache.items.size() == scene.nodes.size();

  // Constrói tudo de lado; só troca no fim, para uma falha não estragar o que está no ar.
  std::vector<Item> items(scene.nodes.size());
  std::map<std::string, Texture> images;
  for (std::size_t i = 0; i < scene.nodes.size(); i++) {
    const Node& node = scene.nodes[i];
    Item& item = items[i];
    if (node.kind == NodeKind::Image) {
      auto loaded = images.find(node.file);
      if (loaded == images.end()) {
        const auto previous = sameScene ? cache.images.find(node.file) : cache.images.end();
        Texture texture = previous != cache.images.end() ? previous->second : loadImage(gpu_, sceneDir / std::filesystem::path(widen(node.file)));
        loaded = images.emplace(node.file, std::move(texture)).first;
      }
      item.texture = loaded->second;
    } else if (node.kind == NodeKind::Text) {
      item.text = textOf(node, slot.fields);
      if (sameScene && cache.items[i].text == item.text && cache.items[i].texture.srv) {
        item.texture = cache.items[i].texture;
        item.originX = cache.items[i].originX;
        item.originY = cache.items[i].originY;
      } else {
        const TextStyle style{widen(node.fontFamily), static_cast<float>(node.fontSize), node.fontWeight, node.color, node.align};
        TextTexture drawn = text_.render(widen(item.text), style);
        item.texture = std::move(drawn.texture);
        item.originX = drawn.originX;
        item.originY = drawn.originY;
      }
    }
  }

  cache.items = std::move(items);
  cache.images = std::move(images);
  cache.scene = slot.scene;
  cache.revision = slot.revision;
}

void SceneRenderer::forget(int layer) {
  if (layer < 1 || static_cast<std::size_t>(layer) > layers_.size()) return;
  LayerCache& cache = layers_[static_cast<std::size_t>(layer - 1)];
  cache.items.clear();
  cache.images.clear();
  cache.scene.reset();
  cache.revision = 0;
}

void SceneRenderer::render(std::span<const LayerSlot> slots) {
  compositor_.begin();
  const double targetWidth = compositor_.width(), targetHeight = compositor_.height();

  for (const LayerSlot& slot : slots) {
    if (slot.state == LayerState::Empty || !slot.scene || slot.layer < 1) continue;
    const auto index = static_cast<std::size_t>(slot.layer - 1);
    if (index >= layers_.size()) continue;
    const LayerCache& cache = layers_[index];
    if (cache.revision != slot.revision || cache.scene.get() != slot.scene.get()) continue;  // não preparada

    const Scene& scene = *slot.scene;
    const SegmentKind kind = slot.state == LayerState::In ? SegmentKind::In : slot.state == LayerState::Out ? SegmentKind::Out : SegmentKind::Hold;

    // Ajuste da cena inteira ao quadro, sem deformar, centrada.
    const double fit = std::min(targetWidth / scene.width, targetHeight / scene.height);
    const double fitX = (targetWidth - scene.width * fit) * 0.5, fitY = (targetHeight - scene.height * fit) * 0.5;
    const double centerX = scene.width * 0.5, centerY = scene.height * 0.5;

    for (std::size_t i = 0; i < scene.nodes.size(); i++) {
      const Node& node = scene.nodes[i];
      const Item& item = cache.items[i];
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
