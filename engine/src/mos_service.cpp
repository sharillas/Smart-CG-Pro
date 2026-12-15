#include "mos_service.h"

#include <nlohmann/json.hpp>
#include <smartcg/core/mos.h>
#include <smartcg/core/mos_gateway.h>
#include <smartcg/core/version.h>

#include <QByteArray>
#include <QDateTime>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <deque>
#include <fstream>
#include <map>
#include <sstream>

#include "log.h"

namespace smartcg {
namespace {

using ordered_json = nlohmann::ordered_json;

constexpr std::size_t kMaxConnections = 8;
constexpr std::size_t kMaxEvents = 30;

}  // namespace

struct MosService::Impl {
  std::filesystem::path configFile;
  std::function<void()> changed;
  MosConfig config;
  std::vector<std::string> problems;
  MosGateway gateway;

  struct Peer {
    MosStreamReader reader;
    bool upper = true;
  };
  std::unique_ptr<QTcpServer> upper, lower;
  std::map<QTcpSocket*, Peer> peers;
  std::string upperError, lowerError;
  long long received = 0, rejected = 0;
  std::deque<ordered_json> events;

  Impl(const std::filesystem::path& workspace, RundownDesk& desk, ProjectStore& store, std::function<void()> onChange)
      : configFile(workspace / "mos.json"),
        changed(std::move(onChange)),
        gateway(desk, store, MosConfig{}, workspace / "estado" / "mos.json") {}

  void record(const std::string& what, const std::string& result) {
    events.push_back({{"time", QDateTime::currentDateTime().toString(Qt::ISODate).toStdString()}, {"what", what}, {"result", result}});
    while (events.size() > kMaxEvents) events.pop_front();
    if (result != "ok") logLine("MOS \"" + what + "\" falhou: " + result);
  }

  void closeAll() {
    for (auto& [socket, peer] : peers) {
      socket->disconnect();
      socket->deleteLater();
    }
    peers.clear();
    upper.reset();
    lower.reset();
    upperError.clear();
    lowerError.clear();
  }

  void answer(QTcpSocket* socket, const Peer& peer, const std::string& message) {
    const std::string isoTime = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss")).toStdString();
    MosGateway::Outcome outcome;
    if (!peer.upper) {
      // Na porta dos objetos só se responde aos batimentos e à identificação; os alinhamentos são da porta superior.
      MosMessage parsed;
      bool readable = true;
      try {
        parsed = parseMosMessage(message);
      } catch (const std::invalid_argument&) {
        readable = false;
      }
      const bool open = !readable || parsed.kind == MosKind::Heartbeat || parsed.kind == MosKind::ReqMachInfo || parsed.kind == MosKind::Other;
      if (!open) {
        outcome.what = parsed.name;
        outcome.result = "os alinhamentos mandam-se para a porta " + std::to_string(config.upperPort);
        outcome.reply = mosAckReply(parsed, config.mosID, outcome.result);
      }
    }
    if (outcome.what.empty()) outcome = gateway.handle(message, isoTime, SMARTCG_VERSION);
    ++received;
    if (outcome.result != "ok") ++rejected;
    if (outcome.what != "heartbeat") record(outcome.what, outcome.result);  // os batimentos são de segundo a segundo: não enchem o registo
    if (outcome.changed && changed) changed();
    if (!outcome.reply.empty()) {
      const std::string bytes = mosFromUtf8(outcome.reply, peer.reader.encoding());
      socket->write(bytes.data(), static_cast<qint64>(bytes.size()));
    }
  }

  void readFrom(QTcpSocket* socket) {
    const auto found = peers.find(socket);
    if (found == peers.end()) return;
    Peer& peer = found->second;
    const QByteArray bytes = socket->readAll();
    const std::vector<std::string> messages = peer.reader.feed(std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size())));
    for (const std::string& message : messages) answer(socket, peer, message);
    if (peer.reader.overflowed()) {
      record("ligação", "mensagem demasiado grande ou ilegível; a ligação fechou");
      ++rejected;
      socket->disconnect();
      peers.erase(socket);
      socket->close();
      socket->deleteLater();
    }
  }

  void accept(QTcpServer* server, bool isUpper) {
    while (server->hasPendingConnections()) {
      QTcpSocket* socket = server->nextPendingConnection();
      if (peers.size() >= kMaxConnections) {
        socket->close();
        socket->deleteLater();
        continue;
      }
      peers.emplace(socket, Peer{{}, isUpper});
      QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] { readFrom(socket); });
      QObject::connect(socket, &QTcpSocket::disconnected, socket, [this, socket] {
        peers.erase(socket);
        socket->deleteLater();
      });
    }
  }

  void listen(std::unique_ptr<QTcpServer>& server, int port, bool isUpper, std::string& error, const char* name) {
    server = std::make_unique<QTcpServer>();
    if (server->listen(QHostAddress(QString::fromStdString(config.bind)), static_cast<quint16>(port))) {
      QTcpServer* raw = server.get();
      QObject::connect(raw, &QTcpServer::newConnection, raw, [this, raw, isUpper] { accept(raw, isUpper); });
      logLine(std::string("MOS (") + name + ") à escuta em " + config.bind + ":" + std::to_string(port));
    } else {
      error = server->errorString().toStdString();
      logLine(std::string("MOS não abriu a porta ") + std::to_string(port) + ": " + error);
      server.reset();
    }
  }

  void openAll() {
    if (!config.enabled) return;
    listen(upper, config.upperPort, true, upperError, "alinhamentos");
    listen(lower, config.lowerPort, false, lowerError, "objetos");
  }

  // false se o ficheiro existe mas não se lê: nada muda.
  bool load() {
    std::string text;
    if (std::ifstream in(configFile, std::ios::binary); in) {
      std::ostringstream all;
      all << in.rdbuf();
      text = all.str();
    } else {
      text = "{}";
    }
    MosConfig loaded;
    try {
      loaded = parseMosConfig(text);
    } catch (const std::invalid_argument& e) {
      problems = {std::string("mos.json: ") + e.what()};
      logLine(problems[0] + "; fica o que já estava");
      return false;
    }
    config = std::move(loaded);
    gateway.setConfig(config);
    problems = config.problems;
    for (const std::string& problem : problems) logLine("mos.json: " + problem);
    return true;
  }
};

MosService::MosService(const std::filesystem::path& workspace, RundownDesk& desk, ProjectStore& store, std::function<void()> changed)
    : impl_(std::make_unique<Impl>(workspace, desk, store, std::move(changed))) {}
MosService::~MosService() { impl_->closeAll(); }

void MosService::start() {
  impl_->load();
  impl_->openAll();
}

void MosService::reload() {
  if (!impl_->load()) return;
  impl_->closeAll();
  impl_->openAll();
}

std::string MosService::statusJson() const {
  const auto listener = [&](int port, bool open, const std::string& error) {
    return ordered_json{{"port", port}, {"listening", open}, {"error", error}};
  };
  ordered_json root;
  root["enabled"] = impl_->config.enabled;
  root["mosID"] = impl_->config.mosID;
  root["bind"] = impl_->config.bind;
  root["project"] = impl_->config.project;
  root["upper"] = listener(impl_->config.upperPort, impl_->upper != nullptr, impl_->upperError);
  root["lower"] = listener(impl_->config.lowerPort, impl_->lower != nullptr, impl_->lowerError);
  root["connections"] = impl_->peers.size();
  root["received"] = impl_->received;
  root["rejected"] = impl_->rejected;
  root["problems"] = impl_->problems;
  root["alignments"] = ordered_json::parse(impl_->gateway.statusJson())["ros"];
  ordered_json events = ordered_json::array();
  for (auto it = impl_->events.rbegin(); it != impl_->events.rend(); ++it) events.push_back(*it);
  root["events"] = std::move(events);
  return root.dump(-1, ' ', false, ordered_json::error_handler_t::replace);
}

}  // namespace smartcg
