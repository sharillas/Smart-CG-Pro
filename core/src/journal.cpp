#include <smartcg/core/journal.h>

#include <nlohmann/json.hpp>
#include <smartcg/core/scene_json.h>

namespace smartcg {

using json = nlohmann::json;

std::string journalJson(std::span<const LayerSlot> slots) {
  json layers = json::array();
  for (const LayerSlot& slot : slots) {
    if ((slot.state != LayerState::In && slot.state != LayerState::Hold) || !slot.scene) continue;
    layers.push_back({{"layer", slot.layer}, {"scene", slot.scene->id}, {"fields", slot.fields}});
  }
  const json root = {{"version", 1}, {"layers", std::move(layers)}};
  return root.dump(2, ' ', false, json::error_handler_t::replace);
}

std::vector<JournalEntry> parseJournal(std::string_view input) {
  std::vector<JournalEntry> entries;
  const json root = json::parse(input, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded() || !root.is_object()) return entries;
  const auto layers = root.find("layers");
  if (layers == root.end() || !layers->is_array()) return entries;

  for (const json& j : *layers) {
    if (!j.is_object()) continue;
    const auto layer = j.find("layer");
    const auto scene = j.find("scene");
    if (layer == j.end() || !layer->is_number_integer() || scene == j.end() || !scene->is_string()) continue;
    JournalEntry entry{static_cast<int>(layer->get<long long>()), scene->get<std::string>(), {}};
    if (entry.layer < 1 || !isValidSceneId(entry.scene)) continue;
    const auto fields = j.find("fields");
    if (fields != j.end() && fields->is_object()) {
      for (const auto& [id, value] : fields->items())
        if (value.is_string()) entry.fields[id] = value.get<std::string>();
    }
    entries.push_back(std::move(entry));
  }
  return entries;
}

}  // namespace smartcg
