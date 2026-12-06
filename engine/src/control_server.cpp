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

  FrameLoop* loop = nullptr;
  OutputsManager* outputsManager = nullptr;
  SceneLibrary* library = nullptr;
  PlayoutDirector* director = nullptr;
  RundownService* rundown = nullptr;
  std::uint64_t rundownRevision = 0;  // a do último alinhamento enviado pelo WebSocket
  std::filesystem::path settingsFile;

  std::string stateEvent() const {
    // O mesmo objeto de /api/state, com "event" à cabeça.
    std::string text = statusJson(loop->status());
    text.insert(1, "\"event\":\"state\",");
    return text;
  }

  std::string rundownEvent() const {
    std::string text = rundown->desk().json(rundown->now());
    text.insert(1, "\"event\":\"rundown\",");
    return text;
  }

  // O alinhamento segue para quem está ligado sempre que muda (por um pedido ou pelo tempo: um item que saiu).
  void broadcastRundown() {
    if (!rundown || rundown->desk().revision() == rundownRevision) return;
    rundownRevision = rundown->desk().revision();
    if (clients.isEmpty()) return;
    const QString message = QString::fromStdString(rundownEvent());
    for (QWebSocket* client : clients) client->sendTextMessage(message);
  }

  void broadcast() {
    if (!loop) return;
    broadcastRundown();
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
  HttpReply image(const HttpRequest& request, bool ofPreview);
  HttpReply rundownCommand(const HttpRequest& request, bool projects);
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
    // Um grafismo posto por aqui ocupa a camada: o item do alinhamento que lá estava deixa de estar no ar.
    if (playout.kind == PlayoutRequest::Kind::Play) rundown->desk().playedOutside(result.layer);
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
        cards = outputsManager->sdi().list ? outputsManager->sdi().list() : SdiDevices{};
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

  // As saídas que não mudam ficam como estão; as outras trocam-se entre dois frames.
  const OutputsManager::Result result = outputsManager->apply(specs);
  if (result.status != 200) return httpError(result.status, result.error);
  if (!saveOutputs(settingsFile, specs)) logLine("não consegui gravar as saídas em definicoes.json");
  logLine("saídas aplicadas: " + std::to_string(specs.size()));
  return jsonReply(dump({{"ok", true}}));
}

// POST /api/rundown e POST /api/projects: a mesa valida, executa e diz o código de erro.
HttpReply ControlServer::Impl::rundownCommand(const HttpRequest& request, bool projects) {
  try {
    const std::string reply = projects ? rundown->desk().projectsCommand(request.body, rundown->now())
                                       : rundown->desk().command(request.body, rundown->now());
    rundown->saveSession();
    return jsonReply(reply);
  } catch (const RundownError& e) {
    return httpError(e.status(), e.what());
  } catch (const std::exception& e) {
    // Nada do que a mesa faz devia chegar aqui; se chegar, o motor responde e continua no ar.
    logLine(std::string("erro inesperado num pedido ao alinhamento: ") + e.what());
    return httpError(500, "o motor não conseguiu cumprir o pedido");
  }
}

HttpReply ControlServer::Impl::image(const HttpRequest& request, bool ofPreview) {
  int width = 480;
  try {
    const std::string asked = httpQueryValue(request.query, "width");
    if (!asked.empty()) width = std::stoi(asked);
  } catch (const std::exception&) {
    width = 480;
  }
  const std::vector<std::uint8_t> png = ofPreview ? loop->previewPng(width) : loop->programPng(width);
  if (png.empty()) return httpError(503, ofPreview ? "não consegui obter a imagem da antevisão" : "não consegui obter a imagem do programa");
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

void ControlServer::attach(FrameLoop& loop, SceneLibrary& library, PlayoutDirector& director, OutputsManager& outputs, RundownService& rundown,
                           const std::filesystem::path& workspace) {
  Impl* s = impl_.get();
  s->outputsManager = &outputs;
  s->loop = &loop;
  s->library = &library;
  s->director = &director;
  s->rundown = &rundown;
  s->settingsFile = workspace / "definicoes.json";

  s->http.route("GET", "/api/state", [s](const HttpRequest&) { return jsonReply(statusJson(s->loop->status())); });
  s->http.route("GET", "/api/scenes", [s](const HttpRequest&) { return s->scenes(); });
  s->http.route("GET", "/api/displays", [s](const HttpRequest&) { return s->displays(); });
  s->http.route("GET", "/api/sdi", [s](const HttpRequest&) {
    const SdiBackend& sdi = s->outputsManager->sdi();
    return jsonReply(sdiDevicesJson(sdi.list ? sdi.list() : SdiDevices{}));
  });
  s->http.route("GET", "/api/program.png", [s](const HttpRequest& request) { return s->image(request, false); });
  s->http.route("GET", "/api/preview.png", [s](const HttpRequest& request) { return s->image(request, true); });
  s->http.route("GET", "/api/rundown", [s](const HttpRequest&) { return jsonReply(s->rundown->desk().json(s->rundown->now())); });
  s->http.route("POST", "/api/rundown", [s](const HttpRequest& request) { return s->rundownCommand(request, false); });
  s->http.route("GET", "/api/projects", [s](const HttpRequest&) { return jsonReply(s->rundown->desk().projectsJson()); });
  s->http.route("POST", "/api/projects", [s](const HttpRequest& request) { return s->rundownCommand(request, true); });
  s->http.route("POST", "/api/playout", [s](const HttpRequest& request) { return s->playout(request); });
  s->http.route("GET", "/api/outputs", [s](const HttpRequest&) {
    const json body = {{"outputs", outputsJson(s->outputsManager->applied())}};
    return jsonReply(body.dump(-1, ' ', false, json::error_handler_t::replace));
  });
  s->http.route("POST", "/api/outputs", [s](const HttpRequest& request) { return s->outputs(request); });
  s->http.route("POST", "/api/clear", [s](const HttpRequest&) {
    const PlayoutResult result = s->director->clearAll();
    if (result.status != 200) return httpError(result.status, result.error);
    s->rundown->desk().clearedOutside();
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
      client->sendTextMessage(QString::fromStdString(s->rundownEvent()));
    }
  });
  QObject::connect(&s->broadcastTimer, &QTimer::timeout, &s->broadcastTimer, [s] { s->broadcast(); });
  s->broadcastTimer.start(40);
}

}  // namespace smartcg
