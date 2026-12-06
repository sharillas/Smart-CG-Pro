#include <smartcg/core/playout_shadow.h>

#include <utility>

namespace smartcg {

PlayoutShadow::PlayoutShadow(int layers) : entries_(static_cast<std::size_t>(layers < 0 ? 0 : layers)) {}

const PlayoutShadow::Entry* PlayoutShadow::at(int layer) const {
  if (layer < 1 || static_cast<std::size_t>(layer) > entries_.size()) return nullptr;
  const Entry& entry = entries_[static_cast<std::size_t>(layer - 1)];
  return entry.scene ? &entry : nullptr;
}

void PlayoutShadow::set(int layer, Entry entry) {
  if (layer < 1 || static_cast<std::size_t>(layer) > entries_.size()) return;
  entries_[static_cast<std::size_t>(layer - 1)] = std::move(entry);
}

FieldValues PlayoutShadow::merged(int layer, const FieldValues& changes) const {
  FieldValues fields;
  if (const Entry* entry = at(layer)) fields = entry->fields;
  for (const auto& [id, value] : changes) fields.insert_or_assign(id, value);
  return fields;
}

void PlayoutShadow::clear(int layer) { set(layer, Entry{}); }

void PlayoutShadow::clearAll() {
  for (Entry& entry : entries_) entry = Entry{};
}

}  // namespace smartcg
