#include <smartcg/core/preset_library.h>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <smartcg/core/scene_json.h>

#include "store_util.h"

namespace smartcg {

namespace fs = std::filesystem;
using namespace store;

namespace {

constexpr const char* kBuiltinSource = "biblioteca";
constexpr const char* kUserSource = "meus";
constexpr const char* kUnsortedCategory = "Outros";
constexpr const char* kUserCategory = "Os meus presets";
constexpr int kDefaultOrder = 1000;

struct Entry {
  PresetInfo info;
  int order = kDefaultOrder;
};

void collect(const fs::path& root, const char* source, bool user, std::vector<Entry>& out) {
  std::error_code ec;
  if (!fs::is_directory(root, ec)) return;
  std::vector<Entry> found;
  for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
    if (!it->is_directory(ec)) continue;
    const std::string folder = utf8(it->path().filename());
    if (!isValidSceneId(folder)) continue;
    std::string text;
    if (!readFile(it->path() / "scene.json", text)) continue;
    Entry entry;
    try {
      const Scene scene = parseScene(text);
      entry.info.name = scene.name;
      entry.info.width = scene.width;
      entry.info.height = scene.height;
    } catch (const SceneError&) {
      continue;  // uma cena que o motor não lê não é oferecida
    }
    entry.info.id = std::string(source) + "/" + folder;
    entry.info.user = user;
    entry.info.category = user ? kUserCategory : kUnsortedCategory;
    std::string meta;
    if (readFile(it->path() / "preset.json", meta)) {
      const nlohmann::json j = nlohmann::json::parse(meta, nullptr, /*allow_exceptions=*/false);
      if (j.is_object()) {
        const auto text_of = [&](const char* key, std::string& into) {
          const auto found_key = j.find(key);
          if (found_key != j.end() && found_key->is_string() && !found_key->get<std::string>().empty()) into = found_key->get<std::string>();
        };
        text_of("category", entry.info.category);
        text_of("description", entry.info.description);
        const auto order = j.find("order");
        if (order != j.end() && order->is_number_integer()) entry.order = static_cast<int>(std::clamp<long long>(order->get<long long>(), -100000, 100000));
      }
    }
    found.push_back(std::move(entry));
  }
  std::sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) {
    if (a.info.category != b.info.category) return lessByName(a.info.category, b.info.category);
    if (a.order != b.order) return a.order < b.order;
    return lessByName(a.info.name, b.info.name);
  });
  for (Entry& entry : found) out.push_back(std::move(entry));
}

}  // namespace

PresetLibrary::PresetLibrary(fs::path builtinDir, fs::path userDir) : builtin_(std::move(builtinDir)), user_(std::move(userDir)) {}

std::vector<PresetInfo> PresetLibrary::list() const {
  std::vector<Entry> entries;
  collect(builtin_, kBuiltinSource, false, entries);
  collect(user_, kUserSource, true, entries);
  std::vector<PresetInfo> result;
  result.reserve(entries.size());
  for (Entry& entry : entries) result.push_back(std::move(entry.info));
  return result;
}

fs::path PresetLibrary::dirOf(const std::string& id) const {
  const auto slash = id.find('/');
  if (slash == std::string::npos) fail(400, "esse preset não tem um nome que sirva");
  const std::string source = id.substr(0, slash), folder = id.substr(slash + 1);
  if ((source != kBuiltinSource && source != kUserSource) || !isValidSceneId(folder) || folder.find_first_of("/\\:") != std::string::npos)
    fail(400, "esse preset não tem um nome que sirva");
  const fs::path dir = (source == kBuiltinSource ? builtin_ : user_) / fromUtf8(folder);
  std::error_code ec;
  if (!fs::is_regular_file(dir / "scene.json", ec)) fail(404, "esse preset já não existe");
  return dir;
}

std::string PresetLibrary::read(const std::string& id) const {
  std::string text;
  if (!readFile(dirOf(id) / "scene.json", text)) fail(404, "esse preset já não existe");
  return text;
}

}  // namespace smartcg
