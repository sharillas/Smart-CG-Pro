#include "control_server.h"

#include <nlohmann/json.hpp>
#include <smartcg/core/protocol.h>
#include <smartcg/outputs/display_output.h>
#include <smartcg/render/strings.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QList>
#include <QTimer>
#include <QWebSocket>
#include <QWebSocketServer>

#include <string>

#include "http_server.h"
#include "log.h"
#include "output_factory.h"

namespace smartcg {
namespace {

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

std::string dump(const ordered_json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }

HttpReply jsonReply(const std::string& body, int status = 200) { return {status, "application/json", QByteArray::fromStdString(body)}; }

}  // namespace

struct ControlServer::Impl {
  HttpServer http;
  QWebSocketServer sockets{QStringLiteral("Smart CG Pro"), QWebSocketServer::NonSecureMode};
  QList<QWebSocket*> clients;
  QTimer broadcastTimer;
  QElapsedTimer sinceBroadcast;
  std::uint64_t broadcastVersion = ~0ull;

  GpuDevice* gpu = nullptr;
  FrameLoop* loop = nullptr;
  SceneLibrary* library = nullptr;
  PlayoutDirector* director = nullptr;
  std::filesystem::path settingsFile;
  SdiBackend sdi;
  std::vector<EngineConfig::OutputSpec> applied;  // as saídas em uso, como foram pedidas

  std::string stateEvent() const {
    // O mesmo objeto de /api/state, com "event" à cabeça.
    std::string text = statusJson(loop->status());
    text.insert(1, "\"event\":\"state\",");
    return text;
  }

  void broadcast() {
    if (!loop) return;
    const std::uint64_t version = loop->stateVersion();
    if (version == broadcastVersion && sinceBroadcast.isValid() && sinceBroadcast.elapsed() < 500) return;
    broadcastVersion = version;
    sinceBroadcast.restart();
    if (clients.isEmpty()) return;
    const QString message = QString::fromStdString(stateEvent());
    for (QWebSocket* client : clients) client->sendTextMessage(message);
  }

  HttpReply playout(const HttpRequest& request);
  HttpReply scenes();
  HttpReply displays();
  HttpReply outputs(const HttpRequest& request);
  HttpReply program(const HttpRequest& request);
};

HttpReply ControlServer::Impl::playout(const HttpRequest& request) {
  try {
    const PlayoutRequest playout = parsePlayout(request.body, 20);
    PlayoutResult result;
    switch (playout.kind) {
      case PlayoutRequest::Kind::Play:
        result = director->play(playout.scene, playout.layer, playout.fields);
        break;
      case PlayoutRequest::Kind::Stop:
        result = director->stop(playout.layer);
        break;
      case PlayoutRequest::Kind::Update:
        result = director->update(playout.layer, playout.fields);
        break;
    }
    if (result.status != 200) return httpError(result.status, result.error);
    return jsonReply(dump({{"ok", true}, {"layer", result.layer}}));
  } catch (const ProtocolError& e) {
    return httpError(e.status, e.what());
  }
}

HttpReply ControlServer::Impl::scenes() {
  ordered_json list = ordered_json::array();
  for (const std::string& id : library->ids()) {
    try {
      const auto scene = library->load(id);
      if (!scene) continue;
      ordered_json fields = ordered_json::array();
      for (const Field& field : scene->fields)
        fields.push_back({{"id", field.id}, {"title", field.title}, {"type", field.type}, {"default", field.defaultValue}});
      list.push_back({{"id", id}, {"name", scene->name}, {"defaultLayer", scene->defaultLayer}, {"fields", std::move(fields)}});
    } catch (const SceneError& e) {
      // Uma cena com erros aparece na lista, marcada, para o operador saber porque não a pode usar.
      list.push_back({{"id", id}, {"name", id}, {"defaultLayer", 10}, {"fields", ordered_json::array()}, {"error", e.what()}});
    }
  }
  return jsonReply(dump({{"scenes", std::move(list)}}));
}

HttpReply ControlServer::Impl::displays() {
  ordered_json list = ordered_json::array();
  for (const DisplayInfo& display : listDisplays())
    list.push_back({{"index", display.index},   {"name", narrow(display.name)},   {"x", display.x},
                    {"y", display.y},           {"width", display.width},         {"height", display.height},
                    {"refreshHz", display.refreshHz}, {"primary", display.primary}});
  return jsonReply(dump({{"displays", std::move(list)}}));
}

HttpReply ControlServer::Impl::outputs(const HttpRequest& request) {
  const json root = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded() || !root.is_object() || !root.contains("outputs") || !root["outputs"].is_array())
    return httpError(400, "o pedido tem de ser {\"outputs\":[{\"display\":1,\"content\":\"fill\"}]}");

  // Valida tudo antes de mexer nas saídas atuais.
  const std::vector<DisplayInfo> known = listDisplays();
  SdiDevices cards;
  bool cardsListed = false;
  std::vector<EngineConfig::OutputSpec> specs;
  for (const json& entry : root["outputs"]) {
    EngineConfig::OutputSpec spec;
    if (entry.is_object() && entry.contains("sdi")) {
      if (!cardsListed) {
        cards = sdi.list ? sdi.list() : SdiDevices{};
        cardsListed = true;
      }
      const std::string problem = parseSdiEntry(entry, cards, spec.sdiSpec);
      if (!problem.empty()) return httpError(422, problem);
      spec.sdi = true;
      for (const EngineConfig::OutputSpec& other : specs)
        if (other.sdi && other.sdiSpec.device == spec.sdiSpec.device)
          return httpError(422, "a placa SDI " + std::to_string(spec.sdiSpec.device) + " está repetida");
      specs.push_back(spec);
      continue;
    }
    if (!entry.is_object() || !entry.contains("display") || !entry["display"].is_number_integer())
      return httpError(400, "cada saída precisa de \"display\" (número do ecrã) e \"content\", ou de \"sdi\" (número da placa) e \"format\"");
    spec.display = entry["display"].get<int>();
    bool exists = false;
    for (const DisplayInfo& display : known) exists = exists || display.index == spec.display;
    if (!exists) return httpError(422, "o ecrã " + std::to_string(spec.display) + " não existe");
    if (entry.contains("content") && !entry["content"].is_string()) return httpError(400, "\"content\" tem de ser texto");
    try {
      spec.content = contentFromName(entry.value("content", std::string("fill")));
    } catch (const std::invalid_argument& e) {
      return httpError(422, e.what());
    }
    for (const EngineConfig::OutputSpec& other : specs)
      if (!other.sdi && other.display == spec.display) return httpError(422, "o ecrã " + std::to_string(spec.display) + " está repetido");
    specs.push_back(spec);
  }

  // Uma placa SDI só pode estar aberta numa saída de cada vez: se o pedido volta a usar uma placa que já
  // está em uso, as saídas atuais fecham-se primeiro (e reabrem-se se as novas falharem).
  bool reopensCard = false;
  for (const EngineConfig::OutputSpec& wanted : specs)
    for (const EngineConfig::OutputSpec& current : applied)
      reopensCard = reopensCard || (wanted.sdi && current.sdi && wanted.sdiSpec.device == current.sdiSpec.device);
  if (reopensCard) loop->setOutputs({});

  BuiltOutputs built = buildOutputs(*gpu, specs, sdi);
  if (!built.problems.empty()) {
    const std::string problem = built.problems.front();
    built.outputs.clear();  // fecha o que chegou a abrir
    if (reopensCard) {
      BuiltOutputs previous = buildOutputs(*gpu, applied, sdi);
      for (const std::string& lost : previous.problems) logLine("ao repor as saídas anteriores: " + lost);
      loop->setOutputs(std::move(previous.outputs));
    }
    return httpError(500, problem);
  }
  loop->setOutputs(std::move(built.outputs));
  applied = specs;
  if (!saveOutputs(settingsFile, specs)) logLine("não consegui gravar as saídas em definicoes.json");
  logLine("saídas aplicadas: " + std::to_string(specs.size()));
  return jsonReply(dump({{"ok", true}}));
}

HttpReply ControlServer::Impl::program(const HttpRequest& request) {
  int width = 480;
  try {
    const std::string asked = httpQueryValue(request.query, "width");
    if (!asked.empty()) width = std::stoi(asked);
  } catch (const std::exception&) {
    width = 480;
  }
  const std::vector<std::uint8_t> png = loop->programPng(width);
  if (png.empty()) return httpError(503, "não consegui obter a imagem do programa");
  return {200, "image/png", QByteArray(reinterpret_cast<const char*>(png.data()), static_cast<qsizetype>(png.size()))};
}

ControlServer::ControlServer() : impl_(std::make_unique<Impl>()) {}

ControlServer::~ControlServer() {
  for (QWebSocket* client : impl_->clients) client->disconnect();
  qDeleteAll(impl_->clients);
}

bool ControlServer::listen(int port, QString* error) {
  QString reason;
  if (!impl_->http.listen(port, &reason)) {
    if (error) *error = QStringLiteral("a porta %1 já está em uso (%2)").arg(port).arg(reason);
    return false;
  }
  if (!impl_->sockets.listen(QHostAddress::LocalHost, static_cast<quint16>(port + 1))) {
    if (error) *error = QStringLiteral("a porta %1 já está em uso (%2)").arg(port + 1).arg(impl_->sockets.errorString());
    return false;
  }
  return true;
}

void ControlServer::attach(GpuDevice& gpu, FrameLoop& loop, SceneLibrary& library, PlayoutDirector& director,
                           const std::filesystem::path& workspace, std::vector<EngineConfig::OutputSpec> applied, SdiBackend sdi) {
  Impl* s = impl_.get();
  s->sdi = std::move(sdi);
  s->applied = std::move(applied);
  s->gpu = &gpu;
  s->loop = &loop;
  s->library = &library;
  s->director = &director;
  s->settingsFile = workspace / "definicoes.json";

  s->http.route("GET", "/api/state", [s](const HttpRequest&) { return jsonReply(statusJson(s->loop->status())); });
  s->http.route("GET", "/api/scenes", [s](const HttpRequest&) { return s->scenes(); });
  s->http.route("GET", "/api/displays", [s](const HttpRequest&) { return s->displays(); });
  s->http.route("GET", "/api/sdi", [s](const HttpRequest&) { return jsonReply(sdiDevicesJson(s->sdi.list ? s->sdi.list() : SdiDevices{})); });
  s->http.route("GET", "/api/program.png", [s](const HttpRequest& request) { return s->program(request); });
  s->http.route("POST", "/api/playout", [s](const HttpRequest& request) { return s->playout(request); });
  s->http.route("GET", "/api/outputs", [s](const HttpRequest&) {
    const json body = {{"outputs", outputsJson(s->applied)}};
    return jsonReply(body.dump(-1, ' ', false, json::error_handler_t::replace));
  });
  s->http.route("POST", "/api/outputs", [s](const HttpRequest& request) { return s->outputs(request); });
  s->http.route("POST", "/api/clear", [s](const HttpRequest&) {
    const PlayoutResult result = s->director->clearAll();
    if (result.status != 200) return httpError(result.status, result.error);
    return jsonReply(dump({{"ok", true}}));
  });
  s->http.route("POST", "/api/shutdown", [](const HttpRequest&) {
    logLine("fecho pedido pela API");
    QTimer::singleShot(100, qApp, [] { QCoreApplication::exit(0); });  // dá tempo à resposta de sair
    return jsonReply(dump({{"ok", true}}));
  });

  QObject::connect(&s->sockets, &QWebSocketServer::newConnection, &s->sockets, [s] {
    while (QWebSocket* client = s->sockets.nextPendingConnection()) {
      s->clients.append(client);
      QObject::connect(client, &QWebSocket::disconnected, client, [s, client] {
        s->clients.removeAll(client);
        client->deleteLater();
      });
      client->sendTextMessage(QString::fromStdString(s->stateEvent()));
    }
  });
  QObject::connect(&s->broadcastTimer, &QTimer::timeout, &s->broadcastTimer, [s] { s->broadcast(); });
  s->broadcastTimer.start(40);
}

}  // namespace smartcg
