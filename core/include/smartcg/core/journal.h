#pragma once

#include <smartcg/core/layers.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

// O que estava no ar, para repor depois de uma falha.
struct JournalEntry {
  int layer;
  std::string scene;
  FieldValues fields;
};

std::string journalJson(std::span<const LayerSlot> slots);           // só camadas a entrar ou em permanência
std::vector<JournalEntry> parseJournal(std::string_view json);       // JSON inválido → lista vazia; entradas erradas saltam-se

}  // namespace smartcg
