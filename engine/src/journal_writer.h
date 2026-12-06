#pragma once

#include <QTimer>

#include <cstdint>
#include <filesystem>
#include <string>

#include "frame_loop.h"

namespace smartcg {

// Grava em disco o diário do que está no ar, sempre que muda, para se poder repor depois de uma falha.
// A gravação faz-se para um ficheiro temporário que depois troca de nome: nunca fica um diário a meio.
class JournalWriter {
 public:
  JournalWriter(FrameLoop& loop, std::filesystem::path file);

 private:
  void check();

  FrameLoop& loop_;
  std::filesystem::path file_;
  QTimer timer_;
  std::uint64_t seenVersion_ = ~0ull;
  std::string written_;
};

// Escreve um ficheiro por inteiro ou não escreve nada. false se falhar.
bool writeFileAtomically(const std::filesystem::path& file, const std::string& content);

}  // namespace smartcg
