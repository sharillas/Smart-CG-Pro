#include <smartcg/render/layer_preparer.h>

#include <smartcg/core/pose.h>

#include <stdexcept>
#include <utility>

namespace smartcg {

LayerPreparer::LayerPreparer(GpuDevice& gpu) : gpu_(gpu) {
  // O primeiro texto custa mais (o Windows carrega as fontes e prepara o Direct2D). Paga-se esse custo
  // aqui, no arranque, e não no primeiro grafismo que for para o ar.
  (void)text_.rasterize(L"Smart CG Pro", TextStyle{});
}

std::shared_ptr<const PreparedLayer> LayerPreparer::prepare(std::shared_ptr<const Scene> scene, const FieldValues& fields,
                                                            const std::filesystem::path& sceneDir, const PreparedLayer* previous) {
  if (!scene) throw std::invalid_argument("falta a cena");
  const bool sameScene = previous && previous->scene.get() == scene.get() && previous->items.size() == scene->nodes.size();

  auto prepared = std::make_shared<PreparedLayer>();
  prepared->items.resize(scene->nodes.size());
  for (std::size_t i = 0; i < scene->nodes.size(); i++) {
    const Node& node = scene->nodes[i];
    PreparedLayer::Item& item = prepared->items[i];
    if (node.kind == NodeKind::Image) {
      auto loaded = prepared->images.find(node.file);
      if (loaded == prepared->images.end()) {
        const Texture* reused = nullptr;
        if (sameScene) {
          const auto old = previous->images.find(node.file);
          if (old != previous->images.end()) reused = &old->second;
        }
        Texture texture = reused ? *reused : loadImage(gpu_, sceneDir / std::filesystem::path(widen(node.file)));
        loaded = prepared->images.emplace(node.file, std::move(texture)).first;
      }
      item.texture = loaded->second;
    } else if (node.kind == NodeKind::Text) {
      item.text = textOf(node, fields);
      const PreparedLayer::Item* old = sameScene ? &previous->items[i] : nullptr;
      if (old && old->text == item.text && old->texture.srv) {
        item.texture = old->texture;
        item.originX = old->originX;
        item.originY = old->originY;
      } else {
        const TextStyle style{widen(node.fontFamily), static_cast<float>(node.fontSize), node.fontWeight, node.color, node.align};
        const TextPixels drawn = text_.rasterize(widen(item.text), style);
        item.texture = uploadBgra(gpu_, drawn.bgra.data(), drawn.width, drawn.height, static_cast<std::size_t>(drawn.width) * 4);
        item.originX = drawn.originX;
        item.originY = drawn.originY;
      }
    }
  }
  prepared->scene = std::move(scene);
  return prepared;
}

}  // namespace smartcg
