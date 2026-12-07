#include "data_service.h"

#include <nlohmann/json.hpp>

#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QString>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <vector>

#include "log.h"

namespace smartcg {
namespace {

using ordered_json = nlohmann::ordered_json;

std::string utf8Replace(const ordered_json& j) { return j.dump(-1, ' ', false, ordered_json::error_handler_t::replace); }

// "csv" ou "json": o que está escrito na fonte; em "auto", o tipo do conteúdo e, se não disser, o primeiro carácter.
std::string chooseFormat(const std::string& format, const std::string& body, const QByteArray& contentType) {
  if (format == "csv" || format == "json") return format;
  if (contentType.toLower().contains("json")) return "json";
  for (char c : body) {
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    return c == '{' || c == '[' ? "json" : "csv";
  }
  return "csv";
}

QString nowText() { return QDateTime::currentDateTime().toString(Qt::ISODate); }

}  // namespace

struct DataService::Impl {
  struct Run {
    SourceSpec spec{};
    qint64 lastStart = std::numeric_limits<qint64>::min() / 2;
    QDateTime modified{};
    qint64 size = -1;
    bool loaded = false;  // um ficheiro já lido com esta data e este tamanho
    QNetworkReply* reply = nullptr;
    QString updated{};          // quando se leu bem pela última vez
    std::string lastError{};    // para só registar o erro quando muda
  };

  std::filesystem::path configFile;
  DataStore store;
  std::map<std::string, Run> runs;
  std::vector<std::string> problems;
  QNetworkAccessManager network;
  QTimer timer;
  QElapsedTimer clock;
  std::function<void()> onChange;
  std::uint64_t notified = 0;

  explicit Impl(std::filesystem::path file) : configFile(std::move(file)) { clock.start(); }

  ~Impl() {
    for (auto& [id, run] : runs) cancel(run);
  }

  static void cancel(Run& run) {
    if (!run.reply) return;
    run.reply->disconnect();  // sem avisos de um pedido que já não interessa
    run.reply->abort();
    run.reply->deleteLater();
    run.reply = nullptr;
  }

  void notify() {
    if (!onChange || store.revision() == notified) return;
    notified = store.revision();
    onChange();
  }

  void fail(Run& run, const std::string& why) {
    store.setError(run.spec.id, why);
    if (why != run.lastError) logLine("fonte \"" + run.spec.id + "\": " + why);
    run.lastError = why;
  }

  void succeed(Run& run) {
    if (!run.lastError.empty()) logLine("fonte \"" + run.spec.id + "\": voltou a ler");
    run.lastError.clear();
    run.updated = nowText();
  }

  void apply(Run& run, const std::string& body, const QByteArray& contentType) {
    try {
      const std::string format = chooseFormat(run.spec.format, body, contentType);
      store.setTable(run.spec.id, format == "json" ? parseJsonData(body) : parseCsv(body));
      succeed(run);
    } catch (const DataError& e) {
      fail(run, e.what());
    }
  }

  void readFile(Run& run) {
    const QString path = QString::fromUtf8(run.spec.location.data(), static_cast<qsizetype>(run.spec.location.size()));
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
      run.loaded = false;
      fail(run, "o ficheiro não existe");
      return;
    }
    if (run.loaded && info.lastModified() == run.modified && info.size() == run.size) return;  // nada mudou
    run.modified = info.lastModified();
    run.size = info.size();
    if (info.size() > static_cast<qint64>(kMaxSourceBytes)) {
      run.loaded = true;
      fail(run, "o ficheiro tem mais de 2 MB");
      return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
      run.loaded = false;  // tenta-se outra vez: o Excel tem o ficheiro trancado enquanto estiver aberto
      fail(run, "não consegui abrir o ficheiro (está aberto noutro programa?)");
      return;
    }
    const QByteArray bytes = file.readAll();
    run.loaded = true;
    apply(run, std::string(bytes.constData(), static_cast<std::size_t>(bytes.size())), QByteArray());
  }

  void startUrl(Run& run) {
    QNetworkRequest request(QUrl(QString::fromStdString(run.spec.location)));
    request.setTransferTimeout(5000);
    request.setMaximumRedirectsAllowed(3);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("SmartCGPro/") + QCoreApplication::applicationVersion().toUtf8());
    QNetworkReply* reply = network.get(request);
    run.reply = reply;
    const std::string id = run.spec.id;
    QObject::connect(reply, &QNetworkReply::readyRead, reply, [reply] {
      if (reply->bytesAvailable() > static_cast<qint64>(kMaxSourceBytes)) {
        reply->setProperty("tooBig", true);
        reply->abort();
      }
    });
    QObject::connect(reply, &QNetworkReply::finished, reply, [this, id, reply] { finishUrl(id, reply); });
  }

  void finishUrl(const std::string& id, QNetworkReply* reply) {
    reply->deleteLater();
    const auto found = runs.find(id);
    if (found == runs.end() || found->second.reply != reply) return;  // a fonte saiu ou foi trocada entretanto
    Run& run = found->second;
    run.reply = nullptr;
    if (reply->property("tooBig").toBool()) {
      fail(run, "a resposta tem mais de 2 MB");
    } else if (reply->error() == QNetworkReply::OperationCanceledError || reply->error() == QNetworkReply::TimeoutError) {
      fail(run, "o servidor não respondeu a tempo");
    } else if (reply->error() != QNetworkReply::NoError && !reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid()) {
      fail(run, reply->errorString().toStdString());
    } else if (const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); status >= 400) {
      fail(run, "o servidor respondeu " + std::to_string(status));
    } else {
      const QByteArray body = reply->readAll();
      if (body.size() > static_cast<qsizetype>(kMaxSourceBytes)) fail(run, "a resposta tem mais de 2 MB");
      else apply(run, std::string(body.constData(), static_cast<std::size_t>(body.size())), reply->header(QNetworkRequest::ContentTypeHeader).toByteArray());
    }
    notify();
  }

  void read(Run& run) {
    run.lastStart = clock.elapsed();
    if (run.spec.kind == SourceSpec::Kind::File) readFile(run);
    else if (!run.reply) startUrl(run);
  }

  void tick() {
    const qint64 now = clock.elapsed();
    for (auto& [id, run] : runs) {
      if (run.reply || now - run.lastStart < static_cast<qint64>(run.spec.interval) * 1000) continue;
      read(run);
    }
    notify();
  }

  static bool sameSource(const SourceSpec& a, const SourceSpec& b) { return a.kind == b.kind && a.location == b.location && a.format == b.format; }

  void loadConfig() {
    std::string text;
    bool exists = false;
    if (std::ifstream in(configFile, std::ios::binary); in) {
      std::ostringstream all;
      all << in.rdbuf();
      text = all.str();
      exists = true;
    }
    SourcesConfig config;
    if (exists) {
      try {
        config = parseSources(text);
      } catch (const std::invalid_argument& e) {
        problems = {std::string("fontes.json: ") + e.what()};
        logLine(problems[0] + "; ficam as fontes que já estavam");
        return;
      }
    }
    problems = config.problems;
    for (const std::string& problem : problems) logLine("fontes.json: " + problem);

    for (auto it = runs.begin(); it != runs.end();) {
      const auto wanted = std::find_if(config.sources.begin(), config.sources.end(), [&](const SourceSpec& s) { return s.id == it->first; });
      if (wanted != config.sources.end() && sameSource(*wanted, it->second.spec)) {
        it->second.spec.interval = wanted->interval;  // só o intervalo mudou: nada recomeça
        ++it;
        continue;
      }
      cancel(it->second);
      store.remove(it->first);
      it = runs.erase(it);
    }
    for (const SourceSpec& spec : config.sources)
      if (!runs.count(spec.id)) runs[spec.id].spec = spec;
  }
};

DataService::DataService(const std::filesystem::path& workspace) : impl_(std::make_unique<Impl>(workspace / "fontes.json")) {}
DataService::~DataService() = default;

const DataStore& DataService::store() const { return impl_->store; }

void DataService::setOnChange(std::function<void()> callback) {
  impl_->onChange = std::move(callback);
  impl_->notified = impl_->store.revision();
}

void DataService::start() {
  impl_->loadConfig();
  impl_->tick();
  QObject::connect(&impl_->timer, &QTimer::timeout, &impl_->timer, [this] { impl_->tick(); });
  impl_->timer.start(250);
}

void DataService::reload() {
  impl_->loadConfig();
  impl_->tick();
}

bool DataService::refresh(const std::string& source) {
  if (!source.empty() && !impl_->runs.count(source)) return false;
  for (auto& [id, run] : impl_->runs) {
    if (!source.empty() && id != source) continue;
    run.loaded = false;  // um ficheiro volta a ler-se mesmo que não tenha mudado
    if (run.reply) continue;
    impl_->read(run);
  }
  impl_->notify();
  return true;
}

std::string DataService::statusJson(bool withValues) const {
  std::map<std::string, DataStore::Status> byId;
  for (const DataStore::Status& status : impl_->store.status()) byId[status.id] = status;
  ordered_json sources = ordered_json::array();
  for (const auto& [id, run] : impl_->runs) {
    const auto status = byId.find(id);
    const std::string error = status == byId.end() ? std::string() : status->second.error;
    const int entries = status == byId.end() ? 0 : status->second.entries;
    const bool hasTable = impl_->store.table(id) != nullptr && entries > 0;
    ordered_json j = {{"id", id},
                      {"kind", run.spec.kind == SourceSpec::Kind::File ? "file" : "url"},
                      {"location", run.spec.location},
                      {"format", run.spec.format},
                      {"interval", run.spec.interval},
                      {"state", !error.empty() ? "error" : hasTable ? "ok" : "loading"},
                      {"error", error},
                      {"entries", entries},
                      {"updated", run.updated.toStdString()}};
    if (withValues)
      if (const DataTable* table = impl_->store.table(id)) {
        ordered_json values = ordered_json::object();
        std::size_t count = 0;
        for (const auto& [path, value] : *table) {
          if (++count > 500) break;
          values[path] = value;
        }
        j["values"] = std::move(values);
        j["truncated"] = table->size() > 500;
      }
    sources.push_back(std::move(j));
  }
  ordered_json root = {{"revision", impl_->store.revision()}, {"sources", std::move(sources)}, {"problems", impl_->problems}};
  return utf8Replace(root);
}

}  // namespace smartcg
