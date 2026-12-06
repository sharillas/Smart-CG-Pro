#include "engine_launcher.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkProxy>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpSocket>

#include <qt_windows.h>

namespace {

// O programa ao lado do Studio (instalado) ou na pasta de build vizinha (em desenvolvimento).
QString findProgram(const QString& name, const QString& buildFolder) {
  const QDir appDir(QCoreApplication::applicationDirPath());
  for (const QString& candidate : {appDir.filePath(name), appDir.filePath(QStringLiteral("../%1/%2").arg(buildFolder, name))})
    if (QFileInfo::exists(candidate)) return QDir::toNativeSeparators(QFileInfo(candidate).canonicalFilePath());
  return QString();
}

void copyFolder(const QString& from, const QString& to) {
  QDir().mkpath(to);
  const QDir source(from);
  for (const QFileInfo& entry : source.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
    const QString target = QDir(to).filePath(entry.fileName());
    if (entry.isDir()) copyFolder(entry.filePath(), target);
    else QFile::copy(entry.filePath(), target);
  }
}

}  // namespace

EngineLauncher::EngineLauncher(QString workspace, int port) : workspace_(std::move(workspace)), port_(port) {}

bool EngineLauncher::ensureRunning() {
  QTcpSocket probe;
  probe.setProxy(QNetworkProxy::NoProxy);
  probe.connectToHost(QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port_));
  if (probe.waitForConnected(300)) return true;  // já há um motor nesta porta

  const QString guard = findProgram(QStringLiteral("smartcg-guard.exe"), QStringLiteral("guard"));
  const QString engine = findProgram(QStringLiteral("smartcg-engine.exe"), QStringLiteral("engine"));
  if (guard.isEmpty() || engine.isEmpty()) {
    error_ = QStringLiteral("Não encontro o motor (smartcg-engine.exe e smartcg-guard.exe) ao lado do Smart CG Pro. Volte a instalar o programa.");
    return false;
  }

  const QString workspace = QDir::toNativeSeparators(workspace_);
  QProcess process;
  process.setProgram(guard);
  process.setArguments({QStringLiteral("--engine"), engine, QStringLiteral("--log-dir"), QDir::toNativeSeparators(QDir(workspace_).filePath(QStringLiteral("registos"))),
                        QStringLiteral("--"), QStringLiteral("--workspace"), workspace, QStringLiteral("--port"), QString::number(port_)});
  process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* arguments) { arguments->flags |= CREATE_NO_WINDOW; });
  launched_ = process.startDetached();
  if (!launched_) error_ = QStringLiteral("Não consegui lançar o motor: %1").arg(process.errorString());
  return launched_;
}

QString EngineLauncher::defaultWorkspace() {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(QStringLiteral("Smart CG Pro"));
}

void EngineLauncher::prepareWorkspace(const QString& workspace) {
  const QDir dir(workspace);
  const bool firstTime = !dir.exists(QStringLiteral("cenas"));
  for (const char* sub : {"cenas", "estado", "registos"}) dir.mkpath(QString::fromLatin1(sub));
  if (!firstTime) return;
  for (const QString& examples : {QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("exemplos/cenas")),
                                  QStringLiteral(SMARTCG_SOURCE_EXEMPLOS "/cenas")}) {
    if (!QDir(examples).exists()) continue;
    copyFolder(examples, dir.filePath(QStringLiteral("cenas")));
    return;
  }
}
