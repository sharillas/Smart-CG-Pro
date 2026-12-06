#include "journal_writer.h"

#include <QSaveFile>

#include "log.h"

namespace smartcg {

bool writeFileAtomically(const std::filesystem::path& file, const std::string& content) {
  QSaveFile out(QString::fromStdWString(file.wstring()));
  if (!out.open(QIODevice::WriteOnly)) return false;
  out.write(content.data(), static_cast<qint64>(content.size()));
  return out.commit();
}

JournalWriter::JournalWriter(FrameLoop& loop, std::filesystem::path file) : loop_(loop), file_(std::move(file)) {
  QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] { check(); });
  timer_.start(50);
}

void JournalWriter::check() {
  const std::uint64_t version = loop_.stateVersion();
  if (version == seenVersion_) return;
  const std::string journal = loop_.journal();
  if (journal.empty()) return;  // ainda não houve nenhum frame: não apagar o diário anterior
  seenVersion_ = version;
  if (journal == written_) return;
  if (writeFileAtomically(file_, journal)) written_ = journal;
  else logLine("não consegui gravar o diário do que está no ar");
}

}  // namespace smartcg
