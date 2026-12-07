#include "links_service.h"

#include <nlohmann/json.hpp>
#include <smartcg/core/links.h>
#include <smartcg/core/osc.h>
#include <smartcg/core/rosstalk.h>
#include <smartcg/core/tsl.h>

#include <QByteArray>
#include <QDateTime>
#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

#include <deque>
#include <fstream>
#include <map>
#include <sstream>

#include "log.h"

namespace smartcg {
namespace {

using ordered_json = nlohmann::ordered_json;

constexpr int kDatagramsPerTurn = 200;  // um dilúvio de pacotes não prende o fio dos pedidos: o resto fica para a volta seguinte
constexpr std::size_t kMaxRossTalkConnections = 8;
constexpr std::size_t kMaxEvents = 30;

struct Stats {
  qint64 received = 0;  // disparos percebidos
  qint64 rejected = 0;  // pacotes ou linhas que não se perceberam
  qint64 ignored = 0;   // percebidos, mas sem nenhuma ligação que lhes responda
};

}  // namespace

struct LinksService::Impl {
  std::filesystem::path configFile;
  Executor execute;
  LinksConfig config;
  std::vector<std::string> problems;

  std::unique_ptr<QUdpSocket> osc, tallySocket;
  std::unique_ptr<QTcpServer> ross;
  std::map<QTcpSocket*, RossTalkReader> readers;
  TallyTracker tracker;
  Stats oscStats, rossStats, tallyStats;
  std::string oscError, rossError, tallyError;
  std::deque<ordered_json> events;

  Impl(std::filesystem::path file, Executor run) : configFile(std::move(file)), execute(std::move(run)) {}

  void record(const char* via, const std::string& what, const std::string& result) {
    events.push_back({{"time", QDateTime::currentDateTime().toString(Qt::ISODate).toStdString()}, {"via", via}, {"what", what}, {"result", result}});
    while (events.size() > kMaxEvents) events.pop_front();
    if (result != "ok") logLine(std::string("disparo ") + via + " \"" + what + "\" falhou: " + result);
  }

  // As ações de um disparo, por ordem; param na primeira que falha.
  void run(const char* via, const std::string& what, const std::vector<std::string>& actions) {
    std::string result = "ok";
    for (const std::string& action : actions) {
      const std::string error = execute(action);
      if (!error.empty()) {
        result = error;
        break;
      }
    }
    record(via, what, result);
  }

  void closeAll() {
    osc.reset();
    tallySocket.reset();
    for (auto& [socket, reader] : readers) {
      socket->disconnect();
      socket->deleteLater();
    }
    readers.clear();
    ross.reset();
    oscError.clear();
    rossError.clear();
    tallyError.clear();
  }

  void readOsc() {
    for (int turn = 0; turn < kDatagramsPerTurn && osc && osc->hasPendingDatagrams(); ++turn) {
      QByteArray datagram;
      const qint64 size = osc->pendingDatagramSize();
      if (size < 0) { osc->readDatagram(nullptr, 0); continue; }
      datagram.resize(size);
      osc->readDatagram(datagram.data(), datagram.size());
      const OscPacket packet = parseOsc({reinterpret_cast<const std::uint8_t*>(datagram.constData()), static_cast<std::size_t>(datagram.size())});
      oscStats.rejected += packet.rejected;
      for (const OscMessage& message : packet.messages) {
        ++oscStats.received;
        const auto actions = actionsForOsc(config, message);
        if (actions.empty()) { ++oscStats.ignored; continue; }
        run("osc", message.address, actions);
      }
    }
    if (osc && osc->hasPendingDatagrams()) QTimer::singleShot(0, osc.get(), [this] { readOsc(); });
  }

  void readTally() {
    for (int turn = 0; turn < kDatagramsPerTurn && tallySocket && tallySocket->hasPendingDatagrams(); ++turn) {
      QByteArray datagram;
      const qint64 size = tallySocket->pendingDatagramSize();
      if (size < 0) { tallySocket->readDatagram(nullptr, 0); continue; }
      datagram.resize(size);
      tallySocket->readDatagram(datagram.data(), datagram.size());
      const TslPacket packet = parseTsl31({reinterpret_cast<const std::uint8_t*>(datagram.constData()), static_cast<std::size_t>(datagram.size())});
      tallyStats.rejected += packet.rejected;
      for (const TallyEvent& event : tracker.update(packet)) {
        ++tallyStats.received;
        const auto actions = actionsForTally(config, event);
        if (actions.empty()) { ++tallyStats.ignored; continue; }
        run("tally", std::to_string(event.source) + ":" + std::to_string(event.lamp) + (event.on ? " on" : " off"), actions);
      }
    }
    if (tallySocket && tallySocket->hasPendingDatagrams()) QTimer::singleShot(0, tallySocket.get(), [this] { readTally(); });
  }

  void readRoss(QTcpSocket* socket) {
    const auto found = readers.find(socket);
    if (found == readers.end()) return;
    RossTalkReader& reader = found->second;
    const int before = reader.rejected();
    const QByteArray bytes = socket->read(4096);
    for (const std::string& command : reader.feed(std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size())))) {
      ++rossStats.received;
      const auto actions = actionsForRossTalk(config, command);
      if (actions.empty()) { ++rossStats.ignored; continue; }
      run("rosstalk", command, actions);
    }
    rossStats.rejected += reader.rejected() - before;
    if (socket->bytesAvailable() > 0) QTimer::singleShot(0, socket, [this, socket] { readRoss(socket); });
  }

  void acceptRoss() {
    while (ross && ross->hasPendingConnections()) {
      QTcpSocket* socket = ross->nextPendingConnection();
      if (readers.size() >= kMaxRossTalkConnections) {
        socket->close();
        socket->deleteLater();
        continue;
      }
      readers.emplace(socket, RossTalkReader{});
      QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] { readRoss(socket); });
      QObject::connect(socket, &QTcpSocket::disconnected, socket, [this, socket] {
        readers.erase(socket);
        socket->deleteLater();
      });
    }
  }

  void openAll() {
    if (config.osc.enabled) {
      osc = std::make_unique<QUdpSocket>();
      if (osc->bind(QHostAddress(QString::fromStdString(config.osc.bind)), static_cast<quint16>(config.osc.port), QAbstractSocket::DontShareAddress)) {
        QObject::connect(osc.get(), &QUdpSocket::readyRead, osc.get(), [this] { readOsc(); });
        logLine("OSC à escuta em " + config.osc.bind + ":" + std::to_string(config.osc.port));
      } else {
        oscError = osc->errorString().toStdString();
        logLine("OSC não abriu a porta " + std::to_string(config.osc.port) + ": " + oscError);
        osc.reset();
      }
    }
    if (config.tally.enabled) {
      tallySocket = std::make_unique<QUdpSocket>();
      if (tallySocket->bind(QHostAddress(QString::fromStdString(config.tally.bind)), static_cast<quint16>(config.tally.port), QAbstractSocket::DontShareAddress)) {
        QObject::connect(tallySocket.get(), &QUdpSocket::readyRead, tallySocket.get(), [this] { readTally(); });
        logLine("tally TSL à escuta em " + config.tally.bind + ":" + std::to_string(config.tally.port));
      } else {
        tallyError = tallySocket->errorString().toStdString();
        logLine("tally não abriu a porta " + std::to_string(config.tally.port) + ": " + tallyError);
        tallySocket.reset();
      }
    }
    if (config.rosstalk.enabled) {
      ross = std::make_unique<QTcpServer>();
      if (ross->listen(QHostAddress(QString::fromStdString(config.rosstalk.bind)), static_cast<quint16>(config.rosstalk.port))) {
        QObject::connect(ross.get(), &QTcpServer::newConnection, ross.get(), [this] { acceptRoss(); });
        logLine("RossTalk à escuta em " + config.rosstalk.bind + ":" + std::to_string(config.rosstalk.port));
      } else {
        rossError = ross->errorString().toStdString();
        logLine("RossTalk não abriu a porta " + std::to_string(config.rosstalk.port) + ": " + rossError);
        ross.reset();
      }
    }
  }

  // false se o ficheiro existe mas não se lê: nada muda.
  bool load() {
    std::string text;
    if (std::ifstream in(configFile, std::ios::binary); in) {
      std::ostringstream all;
      all << in.rdbuf();
      text = all.str();
    } else {
      text = "{}";  // sem ficheiro nada escuta
    }
    LinksConfig loaded;
    try {
      loaded = parseLinks(text);
    } catch (const std::invalid_argument& e) {
      problems = {std::string("ligacoes.json: ") + e.what()};
      logLine(problems[0] + "; ficam as ligações que já estavam");
      return false;
    }
    config = std::move(loaded);
    problems = config.problems;
    for (const std::string& problem : problems) logLine("ligacoes.json: " + problem);
    return true;
  }
};

LinksService::LinksService(const std::filesystem::path& workspace, Executor execute)
    : impl_(std::make_unique<Impl>(workspace / "ligacoes.json", std::move(execute))) {}
LinksService::~LinksService() { impl_->closeAll(); }

void LinksService::start() {
  impl_->load();
  impl_->openAll();
}

void LinksService::reload() {
  if (!impl_->load()) return;
  impl_->closeAll();
  impl_->tracker = TallyTracker{};  // um tally que já estava aceso volta a contar como novo
  impl_->openAll();
}

std::string LinksService::statusJson() const {
  const auto listener = [&](const ListenerConfig& cfg, bool open, const std::string& error, const Stats& stats) {
    return ordered_json{{"enabled", cfg.enabled}, {"port", cfg.port}, {"bind", cfg.bind}, {"listening", open}, {"error", error},
                        {"received", stats.received}, {"rejected", stats.rejected}, {"ignored", stats.ignored}};
  };
  ordered_json root;
  root["osc"] = listener(impl_->config.osc, impl_->osc != nullptr, impl_->oscError, impl_->oscStats);
  root["rosstalk"] = listener(impl_->config.rosstalk, impl_->ross != nullptr, impl_->rossError, impl_->rossStats);
  root["rosstalk"]["connections"] = impl_->readers.size();
  root["tally"] = listener(impl_->config.tally, impl_->tallySocket != nullptr, impl_->tallyError, impl_->tallyStats);
  root["bindings"] = impl_->config.bindings.size();
  root["problems"] = impl_->problems;
  ordered_json events = ordered_json::array();
  for (auto it = impl_->events.rbegin(); it != impl_->events.rend(); ++it) events.push_back(*it);  // o mais recente primeiro
  root["events"] = std::move(events);
  return root.dump(-1, ' ', false, ordered_json::error_handler_t::replace);
}

}  // namespace smartcg
