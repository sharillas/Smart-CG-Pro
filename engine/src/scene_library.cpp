#include "scene_library.h"

#include <smartcg/core/scene_json.h>
#include <smartcg/render/image_loader.h>
#include <smartcg/render/strings.h>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace smartcg {

SceneLibrary::SceneLibrary(std::filesystem::path scenesDir) : dir_(std::move(scenesDir)) {}

std::filesystem::path SceneLibrary::dirOf(const std::string& id) const { return dir_ / std::filesystem::path(widen(id)); }

std::vector<std::string> SceneLibrary::ids() const {
  std::vector<std::string> ids;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code ignored;
    if (!it->is_directory(ignored) || !std::filesystem::is_regular_file(it->path() / "scene.json", ignored)) continue;
    std::string id = narrow(it->path().filename().wstring());
    if (isValidSceneId(id)) ids.push_back(std::move(id));
  }
  std::sort(ids.begin(), ids.end());
  return ids;
}

std::shared_ptr<const Scene> SceneLibrary::load(const std::string& id) {
  if (!isValidSceneId(id)) return nullptr;
  const std::filesystem::path file = dirOf(id) / "scene.json";

  const std::lock_guard lock(mutex_);
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec)) {
    cache_.erase(id);
    return nullptr;
  }
  const auto time = std::filesystem::last_write_time(file, ec);
  const auto size = std::filesystem::file_size(file, ec);
  const auto cached = cache_.find(id);
  if (cached != cache_.end() && cached->second.time == time && cached->second.size == size) return cached->second.scene;

  std::ifstream in(file, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  Scene scene = parseScene(text.str());  // lança SceneError; nesse caso não se guarda nada
  scene.id = id;                         // a pasta manda: é por ela que a cena se encontra
  auto shared = std::make_shared<const Scene>(std::move(scene));
  cache_[id] = Entry{time, size, shared};
  return shared;
}

void SceneLibrary::checkImages(const Scene& scene) const {
  const std::filesystem::path dir = dirOf(scene.id);
  for (const Node& node : scene.nodes)
    if (node.kind == NodeKind::Image) (void)decodeImage(dir / std::filesystem::path(widen(node.file)));
}

}  // namespace smartcg
