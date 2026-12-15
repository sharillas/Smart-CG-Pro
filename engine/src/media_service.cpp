#include "media_service.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>

#include <atomic>
#include <chrono>
#include <memory>

namespace smartcg {

QString ffmpegProgram() {
  const QByteArray chosen = qgetenv("SMARTCG_FFMPEG");
  if (!chosen.isEmpty()) {
    const QFileInfo info(QString::fromLocal8Bit(chosen));
    return info.isFile() ? QDir::toNativeSeparators(info.absoluteFilePath()) : QString();
  }
  const QString beside = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("ffmpeg.exe"));
  if (QFileInfo(beside).isFile()) return QDir::toNativeSeparators(beside);
  return QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
}

std::unique_ptr<MediaImporter> makeMediaImporter() {
  const auto stopping = std::make_shared<std::atomic<bool>>(false);
  const MediaImporter::Runner runner = [stopping](const std::vector<std::string>& arguments, std::string& output) {
    const QString program = ffmpegProgram();
    if (program.isEmpty()) {
      output = "não encontro o ffmpeg";
      return 1;
    }
    QStringList list;
    for (const std::string& argument : arguments) list << QString::fromUtf8(argument.data(), static_cast<qsizetype>(argument.size()));
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(program, list);
    if (!process.waitForStarted(10000)) {
      output = "não consegui lançar o ffmpeg";
      return 1;
    }
    const auto started = std::chrono::steady_clock::now();
    while (!process.waitForFinished(250)) {
      const bool tooLong = std::chrono::steady_clock::now() - started > std::chrono::minutes(30);
      if (!stopping->load() && !tooLong) continue;
      process.kill();
      process.waitForFinished(5000);
      output = stopping->load() ? "o motor fechou durante a conversão" : "o ffmpeg demorou mais de 30 minutos e foi interrompido";
      return 1;
    }
    output = process.readAll().toStdString();
    return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : 1;
  };
  return std::make_unique<MediaImporter>(runner, [] { return !ffmpegProgram().isEmpty(); }, [stopping] { stopping->store(true); });
}

}  // namespace smartcg
