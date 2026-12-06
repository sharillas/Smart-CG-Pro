#include <smartcg/core/rundown.h>

#include <nlohmann/json.hpp>
#include <smartcg/core/scene_json.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace smartcg {

using json = nlohmann::json;

namespace {

[[noreturn]] void fail(int status, const std::string& message) { throw RundownError(status, message); }

RundownItem* find(Rundown& rundown, std::string_view id) {
  for (RundownItem& item : rundown.items)
    if (item.id == id) return &item;
  return nullptr;
}

RundownItem& need(Rundown& rundown, std::string_view id) {
  RundownItem* item = find(rundown, id);
  if (!item) fail(404, "esse item já não está no alinhamento");
  return *item;
}

// Lança 400 se o item tiver um valor que não serve.
void check(const RundownItem& item, int maxLayers) {
  if (!isValidSceneId(item.scene)) fail(400, "falta a cena do item, ou o nome dela não serve");
  if (item.layer < 1 || item.layer > maxLayers) fail(400, "a camada tem de estar entre 1 e " + std::to_string(maxLayers));
  if (!validKey(item.key)) fail(400, "a tecla tem de ser uma de F1 a F12, ou nenhuma");
  if (!(item.duration >= 0) || item.duration > kMaxDuration) fail(400, "o tempo no ar tem de estar entre 0 e 86400 segundos");
  if (item.name.size() > kMaxNameBytes) fail(400, "o nome do item é comprido demais");
  if (item.fields.size() > kMaxItemFields) fail(400, "o item tem campos a mais");
  for (const auto& [id, value] : item.fields)
    if (id.empty() || id.size() > kMaxNameBytes || value.size() > kMaxFieldBytes) fail(400, "um dos campos é comprido demais");
}

// Tira a tecla a quem a tiver, menos a `keeper`.
void claimKey(Rundown& rundown, const std::string& key, std::string_view keeper) {
  if (key.empty()) return;
  for (RundownItem& other : rundown.items)
    if (other.key == key && other.id != keeper) other.key.clear();
}

// Corta o texto a `max` bytes sem partir um carácter UTF-8 ao meio.
std::string cut(std::string text, std::size_t max) {
  if (text.size() <= max) return text;
  std::size_t end = max;
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) end--;
  text.resize(end);
  return text;
}

// O número de um id da forma "i<algarismos>"; 0 se for de outra forma.
long long idNumber(std::string_view id) {
  if (id.size() < 2 || id.size() > 10 || id[0] != 'i') return 0;
  long long n = 0;
  for (char c : id.substr(1)) {
    if (c < '0' || c > '9') return 0;
    n = n * 10 + (c - '0');
  }
  return n;
}

}  // namespace

bool validKey(std::string_view key) {
  if (key.empty()) return true;
  static constexpr std::array<std::string_view, 12> keys{"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};
  return std::find(keys.begin(), keys.end(), key) != keys.end();
}

bool validId(std::string_view id) {
  if (id.empty() || id.size() > 48) return false;
  return std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

std::string slugFor(std::string_view name) {
  // As letras acentuadas de U+00C0 a U+00FF, sem acento; '-' para o que não é letra.
  static constexpr std::string_view latin = "aaaaaa-ceeeeiiii-nooooo-ouuuuy--aaaaaa-ceeeeiiii-nooooo-ouuuuy-y";
  std::string slug;
  const auto separator = [&] {
    if (!slug.empty() && slug.back() != '-') slug += '-';
  };
  for (std::size_t i = 0; i < name.size(); i++) {
    const auto c = static_cast<unsigned char>(name[i]);
    if (c < 0x80) {
      if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) slug += static_cast<char>(c);
      else if (c >= 'A' && c <= 'Z') slug += static_cast<char>(c - 'A' + 'a');
      else separator();
      continue;
    }
    // Um carácter de vários bytes: só os de dois bytes entre U+00C0 e U+00FF têm tradução.
    char mapped = '-';
    if (c == 0xC3 && i + 1 < name.size()) {
      const auto low = static_cast<unsigned char>(name[i + 1]);
      if (low >= 0x80 && low <= 0xBF) mapped = latin[low - 0x80];
    }
    while (i + 1 < name.size() && (static_cast<unsigned char>(name[i + 1]) & 0xC0) == 0x80) i++;
    if (mapped == '-') separator();
    else slug += mapped;
  }
  const auto trim = [&] {
    while (!slug.empty() && slug.back() == '-') slug.pop_back();
  };
  trim();
  if (slug.size() > 40) slug.resize(40);
  trim();
  if (slug.empty()) return "sem-nome";
  // Nomes que o Windows reserva para dispositivos.
  static constexpr std::array<std::string_view, 22> reserved{"con",  "prn",  "aux",  "nul",  "com1", "com2", "com3", "com4",
                                                               "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3",
                                                               "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
  if (std::find(reserved.begin(), reserved.end(), slug) != reserved.end()) slug = "p-" + slug;
  return slug;
}

std::string itemTitle(const RundownItem& item, std::span<const std::string> fieldOrder) {
  if (!item.name.empty()) return item.name;
  for (const std::string& id : fieldOrder) {
    const auto it = item.fields.find(id);
    if (it != item.fields.end() && !it->second.empty()) return it->second;
  }
  for (const auto& [id, value] : item.fields)
    if (!value.empty() && std::find(fieldOrder.begin(), fieldOrder.end(), id) == fieldOrder.end()) return value;
  return item.scene;
}

const RundownItem* findItem(const Rundown& rundown, std::string_view id) {
  for (const RundownItem& item : rundown.items)
    if (item.id == id) return &item;
  return nullptr;
}

int indexOf(const Rundown& rundown, std::string_view id) {
  for (std::size_t i = 0; i < rundown.items.size(); i++)
    if (rundown.items[i].id == id) return static_cast<int>(i);
  return -1;
}

std::string addItem(Rundown& rundown, RundownItem item, std::string_view afterId, int maxLayers) {
  check(item, maxLayers);
  if (rundown.items.size() >= kMaxRundownItems) fail(409, "o alinhamento está cheio (2000 itens)");
  item.id = "i" + std::to_string(rundown.next++);
  claimKey(rundown, item.key, item.id);
  const int after = indexOf(rundown, afterId);
  const std::string id = item.id;
  if (after < 0) rundown.items.push_back(std::move(item));
  else rundown.items.insert(rundown.items.begin() + after + 1, std::move(item));
  return id;
}

void editItem(Rundown& rundown, std::string_view id, const ItemEdit& edit, int maxLayers) {
  RundownItem& item = need(rundown, id);
  RundownItem changed = item;
  if (edit.name) changed.name = *edit.name;
  if (edit.layer) changed.layer = *edit.layer;
  if (edit.key) changed.key = *edit.key;
  if (edit.duration) changed.duration = *edit.duration;
  if (edit.fields)
    for (const auto& [field, value] : *edit.fields) changed.fields[field] = value;
  check(changed, maxLayers);
  claimKey(rundown, changed.key, changed.id);
  item = std::move(changed);
}

RundownItem removeItem(Rundown& rundown, std::string_view id) {
  const int index = indexOf(rundown, id);
  if (index < 0) fail(404, "esse item já não está no alinhamento");
  RundownItem removed = std::move(rundown.items[static_cast<std::size_t>(index)]);
  rundown.items.erase(rundown.items.begin() + index);
  return removed;
}

void moveItem(Rundown& rundown, std::string_view id, int toIndex) {
  const int from = indexOf(rundown, id);
  if (from < 0) fail(404, "esse item já não está no alinhamento");
  const int to = std::clamp(toIndex, 0, static_cast<int>(rundown.items.size()) - 1);
  RundownItem item = std::move(rundown.items[static_cast<std::size_t>(from)]);
  rundown.items.erase(rundown.items.begin() + from);
  rundown.items.insert(rundown.items.begin() + to, std::move(item));
}

std::string duplicateItem(Rundown& rundown, std::string_view id) {
  RundownItem copy = need(rundown, id);
  copy.key.clear();
  const int layer = copy.layer;  // já foi validada quando o original entrou
  return addItem(rundown, std::move(copy), id, layer);
}

void insertItem(Rundown& rundown, RundownItem item, int index) {
  if (!validId(item.id)) fail(400, "o item a repor não tem um id que sirva");
  if (find(rundown, item.id)) fail(409, "esse item já está no alinhamento");
  if (rundown.items.size() >= kMaxRundownItems) fail(409, "o alinhamento está cheio (2000 itens)");
  // A tecla pode ter sido dada a outro entretanto: fica com quem a tem agora.
  for (const RundownItem& other : rundown.items)
    if (!item.key.empty() && other.key == item.key) item.key.clear();
  rundown.next = static_cast<int>(std::max<long long>(rundown.next, idNumber(item.id) + 1));
  const int at = std::clamp(index, 0, static_cast<int>(rundown.items.size()));
  rundown.items.insert(rundown.items.begin() + at, std::move(item));
}

std::string rundownJson(const Rundown& rundown) {
  json items = json::array();
  for (const RundownItem& item : rundown.items)
    items.push_back({{"id", item.id},       {"scene", item.scene}, {"name", item.name},       {"layer", item.layer},
                     {"fields", item.fields}, {"key", item.key},     {"duration", item.duration}});
  const json root = {{"format", "smartcg.rundown"}, {"version", 1}, {"name", rundown.name}, {"next", rundown.next}, {"items", std::move(items)}};
  return root.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

Rundown parseRundown(std::string_view input, int maxLayers) {
  const json root = json::parse(input, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded() || !root.is_object() || root.value("format", json()) != "smartcg.rundown")
    fail(422, "o ficheiro não é um alinhamento do Smart CG Pro");
  if (root.value("version", json()) != 1) fail(422, "o alinhamento foi gravado por uma versão mais recente do Smart CG Pro");

  Rundown rundown;
  const auto text = [](const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
  };
  rundown.name = cut(text(root, "name"), kMaxNameBytes);
  long long next = 1;
  if (const auto it = root.find("next"); it != root.end() && it->is_number_integer()) next = it->get<long long>();

  const auto items = root.find("items");
  if (items != root.end() && items->is_array()) {
    for (const json& j : *items) {
      if (!j.is_object() || rundown.items.size() >= kMaxRundownItems) continue;
      RundownItem item;
      item.id = text(j, "id");
      item.scene = text(j, "scene");
      if (!validId(item.id) || findItem(rundown, item.id) || !isValidSceneId(item.scene)) continue;
      item.name = cut(text(j, "name"), kMaxNameBytes);
      if (const auto it = j.find("layer"); it != j.end() && it->is_number_integer()) {
        const long long layer = it->get<long long>();
        if (layer >= 1 && layer <= maxLayers) item.layer = static_cast<int>(layer);
      }
      item.layer = std::min(item.layer, maxLayers);
      item.key = text(j, "key");
      if (!validKey(item.key)) item.key.clear();
      if (const auto it = j.find("duration"); it != j.end() && it->is_number()) {
        const double duration = it->get<double>();
        if (std::isfinite(duration) && duration > 0) item.duration = std::min(duration, kMaxDuration);
      }
      if (const auto it = j.find("fields"); it != j.end() && it->is_object()) {
        for (const auto& [id, value] : it->items())
          if (value.is_string() && !id.empty() && id.size() <= kMaxNameBytes && item.fields.size() < kMaxItemFields &&
              value.get_ref<const std::string&>().size() <= kMaxFieldBytes)
            item.fields[id] = value.get<std::string>();
      }
      claimKey(rundown, item.key, item.id);
      next = std::max(next, idNumber(item.id) + 1);
      rundown.items.push_back(std::move(item));
    }
  }
  rundown.next = static_cast<int>(std::clamp<long long>(next, 1, 2000000000));
  return rundown;
}

}  // namespace smartcg
