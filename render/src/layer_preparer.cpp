#include <smartcg/render/layer_preparer.h>

#include <smartcg/core/pose.h>

#include <algorithm>
#include <cmath>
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

bool isVectorImage(const std::string& file) {
  if (file.size() < 4) return false;
  std::string end = file.substr(file.size() - 4);
  std::transform(end.begin(), end.end(), end.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); });
  return end == ".svg";
}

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
      // Um vetorial desenha-se no tamanho a que vai aparecer na saída: o mesmo ficheiro em dois tamanhos são
      // duas texturas. Sem largura e altura na cena, fica com o tamanho que o ficheiro disser.
      const bool vector = isVectorImage(node.file);
      int pixelsWide = 0, pixelsHigh = 0;
      if (vector && node.width > 0 && node.height > 0) {
        const double fit = outputWidth_ > 0 && outputHeight_ > 0 && scene->width > 0 && scene->height > 0
                               ? std::min(static_cast<double>(outputWidth_) / scene->width, static_cast<double>(outputHeight_) / scene->height)
                               : 1.0;
        pixelsWide = static_cast<int>(std::clamp(std::lround(node.width * fit), 1L, 16384L));
        pixelsHigh = static_cast<int>(std::clamp(std::lround(node.height * fit), 1L, 16384L));
      }
      const std::string key = vector ? node.file + "@" + std::to_string(pixelsWide) + "x" + std::to_string(pixelsHigh) : node.file;
      auto loaded = prepared->images.find(key);
      if (loaded == prepared->images.end()) {
        const std::filesystem::path file = sceneDir / std::filesystem::path(widen(node.file));
        PreparedLayer::FileStamp stamp;
        const Texture* reused = nullptr;
        if (sameScene || otherVersion) {
          const auto old = previous->images.find(key);
          const auto oldStamp = previous->stamps.find(key);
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
        Texture texture;
        if (reused) {
          texture = *reused;
        } else if (!vector) {
          texture = loadImage(gpu_, file);
        } else {
          if (!vectorDecoder_) throw ImageError("este motor não lê imagens SVG: " + node.file);
          const ImagePixels pixels = vectorDecoder_(file, pixelsWide, pixelsHigh);
          if (pixels.width <= 0 || pixels.height <= 0 || pixels.bgra.size() < static_cast<std::size_t>(pixels.width) * static_cast<std::size_t>(pixels.height) * 4)
            throw ImageError("o SVG não tem nada para desenhar: " + node.file);
          texture = uploadBgra(gpu_, pixels.bgra.data(), pixels.width, pixels.height, static_cast<std::size_t>(pixels.width) * 4);
        }
        loaded = prepared->images.emplace(key, std::move(texture)).first;
        prepared->stamps[key] = stamp;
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
