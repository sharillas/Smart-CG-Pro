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

namespace {

// O estado do ficheiro de uma imagem; vazio se não existir.
PreparedLayer::FileStamp stampOf(const std::filesystem::path& file) {
  std::error_code ec;
  PreparedLayer::FileStamp stamp;
  stamp.time = std::filesystem::last_write_time(file, ec);
  if (ec) return {};
  stamp.size = std::filesystem::file_size(file, ec);
  return ec ? PreparedLayer::FileStamp{} : stamp;
}

// Dois nós de texto desenham-se iguais se o texto for o mesmo?
bool sameLook(const Node& a, const Node& b) {
  return a.kind == NodeKind::Text && b.kind == NodeKind::Text && a.fontFamily == b.fontFamily && a.fontSize == b.fontSize &&
         a.fontWeight == b.fontWeight && a.align == b.align && a.color.r == b.color.r && a.color.g == b.color.g && a.color.b == b.color.b &&
         a.color.a == b.color.a;
}

}  // namespace

std::shared_ptr<const PreparedLayer> LayerPreparer::prepare(std::shared_ptr<const Scene> scene, const FieldValues& fields,
                                                            const std::filesystem::path& sceneDir, const PreparedLayer* previous) {
  if (!scene) throw std::invalid_argument("falta a cena");
  const bool sameScene = previous && previous->scene.get() == scene.get() && previous->items.size() == scene->nodes.size();
  // Outra versão da cena, vinda da mesma pasta: reaproveita-se o que se confirmar que não mudou.
  const bool otherVersion = previous && !sameScene && previous->scene && previous->dir == sceneDir &&
                            previous->items.size() == previous->scene->nodes.size();
  auto prepared = std::make_shared<PreparedLayer>();
  prepared->dir = sceneDir;
  prepared->items.resize(scene->nodes.size());

  for (std::size_t i = 0; i < scene->nodes.size(); i++) {
    const Node& node = scene->nodes[i];
    PreparedLayer::Item& item = prepared->items[i];
    if (node.kind == NodeKind::Image) {
      auto loaded = prepared->images.find(node.file);
      if (loaded == prepared->images.end()) {
        const std::filesystem::path file = sceneDir / std::filesystem::path(widen(node.file));
        PreparedLayer::FileStamp stamp;
        const Texture* reused = nullptr;
        if (sameScene || otherVersion) {
          const auto old = previous->images.find(node.file);
          const auto oldStamp = previous->stamps.find(node.file);
          if (old != previous->images.end()) {
            if (sameScene) {
              reused = &old->second;
              if (oldStamp != previous->stamps.end()) stamp = oldStamp->second;
            } else {
              stamp = stampOf(file);
              if (oldStamp != previous->stamps.end() && stamp == oldStamp->second && stamp != PreparedLayer::FileStamp{}) reused = &old->second;
            }
          }
        }
        if (!reused && stamp == PreparedLayer::FileStamp{}) stamp = stampOf(file);
        Texture texture = reused ? *reused : loadImage(gpu_, file);
        loaded = prepared->images.emplace(node.file, std::move(texture)).first;
        prepared->stamps[node.file] = stamp;
      }
      item.texture = loaded->second;
    } else if (node.kind == NodeKind::Text) {
      item.text = textOf(node, fields);
      const PreparedLayer::Item* old = sameScene ? &previous->items[i] : nullptr;
      if (otherVersion) {
        const std::vector<Node>& before = previous->scene->nodes;
        for (std::size_t j = 0; j < before.size() && !old; j++)
          if (before[j].id == node.id && sameLook(before[j], node)) old = &previous->items[j];
      }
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
