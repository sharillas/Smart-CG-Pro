#include "engine_config.h"

#include <smartcg/core/video_format.h>

#include <stdexcept>
#include <string>

namespace smartcg {
namespace {

[[noreturn]] void fail(const QString& message) { throw std::invalid_argument(message.toStdString()); }

int integerOption(const QString& option, const QString& value, int min, int max) {
  bool ok = false;
  const int n = value.toInt(&ok);
  if (!ok || n < min || n > max) fail(QStringLiteral("%1: \"%2\" não serve; tem de ser um número entre %3 e %4").arg(option, value).arg(min).arg(max));
  return n;
}

EngineConfig::OutputSpec outputOption(const QString& value) {
  const QStringList parts = value.split(':');
  EngineConfig::OutputSpec spec;
  if (parts.size() == 2 && parts[0] == QLatin1String("null")) {
    bool ok = false;
    spec.null = true;
    spec.nullFps = parts[1].toDouble(&ok);
    if (!ok || spec.nullFps < 1 || spec.nullFps > 240) fail(QStringLiteral("--output %1: os fps têm de estar entre 1 e 240").arg(value));
    return spec;
  }
  if (parts.size() == 3 && parts[0] == QLatin1String("display")) {
    bool ok = false;
    spec.display = parts[1].toInt(&ok);
    if (!ok || spec.display < 1) fail(QStringLiteral("--output %1: o ecrã é um número a partir de 1").arg(value));
    try {
      spec.content = contentFromName(parts[2].toStdString());
    } catch (const std::invalid_argument& e) {
      fail(QStringLiteral("--output %1: %2").arg(value, QString::fromUtf8(e.what())));
    }
    return spec;
  }
  if ((parts.size() == 3 || parts.size() == 4) && parts[0] == QLatin1String("sdi")) {
    bool ok = false;
    spec.sdi = true;
    spec.sdiSpec.device = parts[1].toInt(&ok);
    if (!ok || spec.sdiSpec.device < 1) fail(QStringLiteral("--output %1: a placa é um número a partir de 1").arg(value));
    spec.sdiSpec.format = parts[2].toStdString();
    if (!findVideoFormat(spec.sdiSpec.format)) fail(QStringLiteral("--output %1: o formato \"%2\" não existe").arg(value, parts[2]));
    if (parts.size() == 4) {
      if (parts[3] == QLatin1String("external")) spec.sdiSpec.keyer = KeyerMode::External;
      else if (parts[3] == QLatin1String("internal")) spec.sdiSpec.keyer = KeyerMode::Internal;
      else fail(QStringLiteral("--output %1: o keyer é external ou internal").arg(value));
    }
    return spec;
  }
  fail(QStringLiteral("--output %1: use display:<ecrã>:<fill|fill-straight|key|preview>, sdi:<placa>:<formato>[:external|internal] ou null:<fps>")
           .arg(value));
}

}  // namespace

EngineConfig parseArgs(const QStringList& args) {
  EngineConfig config;
  for (qsizetype i = 0; i < args.size(); i++) {
    const QString& option = args[i];
    const auto value = [&]() -> const QString& {
      if (i + 1 >= args.size()) fail(QStringLiteral("falta o valor de %1").arg(option));
      return args[++i];
    };
    if (option == QLatin1String("--workspace")) config.workspace = std::filesystem::path(value().toStdWString());
    else if (option == QLatin1String("--library")) config.library = std::filesystem::path(value().toStdWString());
    else if (option == QLatin1String("--port")) config.port = integerOption(option, value(), 1, 65534);
    else if (option == QLatin1String("--width")) config.width = integerOption(option, value(), 16, 16384);
    else if (option == QLatin1String("--height")) config.height = integerOption(option, value(), 16, 16384);
    else if (option == QLatin1String("--output")) config.outputs.push_back(outputOption(value()));
    else if (option == QLatin1String("--warp")) config.warp = true;
    else if (option == QLatin1String("--no-restore")) config.restore = false;
    else if (option == QLatin1String("--version")) config.versionOnly = true;
    else if (option == QLatin1String("--list-sdi")) config.listSdiOnly = true;
    else fail(QStringLiteral("opção desconhecida: %1").arg(option));
  }
  if (!config.versionOnly && !config.listSdiOnly && config.workspace.empty()) fail(QStringLiteral("falta a pasta de trabalho: --workspace <pasta>"));
  return config;
}

}  // namespace smartcg
