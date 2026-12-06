#include "control_server.h"

#include <nlohmann/json.hpp>
#include <smartcg/core/protocol.h>
#include <smartcg/outputs/display_output.h>
#include <smartcg/render/image_loader.h>
#include <smartcg/render/strings.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QList>
#include <QTcpServer>
#include <QTimer>
#include <QUrlQuery>
#include <QWebSocket>
#include <QWebSocketServer>

#include <string>

#include "log.h"
#include "output_factory.h"

namespace smartcg {
namespace {

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;
using Status = QHttpServerResponder::StatusCode;

std::string dump(const ordered_json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }

QHttpServerResponse jsonResponse(const std::string& body, Status status = Status::Ok) {
  return QHttpServerResponse(QByteArrayLiteral("application/json"), QByteArray::fromStdString(body), status);
}

QHttpServerResponse errorResponse(Status status, const std::string& message) {
  return jsonResponse(dump({{"error", message}}), status);
}

}  // namespace

struct ControlServer::Impl {
  QHttpServer http;
  QWebSocketServer sockets{QStringLiteral("Smart CG Pro"), QWebSocketServer::NonSecureMode};
  QList<QWebSocket*> clients;
  QTimer broadcastTimer;
  QElapsedTimer sinceBroadcast;
  std::uint64_t broadcastVersion = ~0ull;

  GpuDevice* gpu = nullptr;
  FrameLoop* loop = nullptr;
  SceneLibrary* library = nullptr;
  std::filesystem::path settingsFile;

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

  QHttpServerResponse playout(const QHttpServerRequest& request);
  QHttpServerResponse scenes();
  QHttpServerResponse displays();
  QHttpServerResponse outputs(const QHttpServerRequest& request);
  QHttpServerResponse program(const QHttpServerRequest& request);
};

QHttpServerResponse ControlServer::Impl::playout(const QHttpServerRequest& request) {
  try {
    const PlayoutRequest playout = parsePlayout(request.body().toStdString(), 20);
    int layer = playout.layer;
    Command command{Command::Type::Out};
    switch (playout.kind) {
      case PlayoutRequest::Kind::Play: {
        std::shared_ptr<const Scene> scene;
        try {
          scene = library->load(playout.scene);
          if (!scene) return errorResponse(Status::NotFound, "a cena \"" + playout.scene + "\" não existe");
          library->checkImages(*scene);  // antes de mexer no que está no ar
        } catch (const SceneError& e) {
          return errorResponse(Status::UnprocessableEntity, "a cena \"" + playout.scene + "\" tem erros: " + e.what());
        } catch (const ImageError& e) {
          return errorResponse(Status::UnprocessableEntity, "a cena \"" + playout.scene + "\" não pode ir para o ar: " + e.what());
        }
        if (layer == 0) layer = scene->defaultLayer;
        command = {Command::Type::Take, layer, std::move(scene), playout.fields};
        break;
      }
      case PlayoutRequest::Kind::Stop:
        command = {Command::Type::Out, layer};
        break;
      case PlayoutRequest::Kind::Update:
        command = {Command::Type::Update, layer, nullptr, playout.fields};
        break;
    }
    if (!loop->submit(std::move(command))) return errorResponse(Status::ServiceUnavailable, "pedidos demais ao mesmo tempo; repita");
    return jsonResponse(dump({{"ok", true}, {"layer", layer}}));
  } catch (const ProtocolError& e) {
    return errorResponse(static_cast<Status>(e.status), e.what());
  }
}

QHttpServerResponse ControlServer::Impl::scenes() {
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
  return jsonResponse(dump({{"scenes", std::move(list)}}));
}

QHttpServerResponse ControlServer::Impl::displays() {
  ordered_json list = ordered_json::array();
  for (const DisplayInfo& display : listDisplays())
    list.push_back({{"index", display.index},   {"name", narrow(display.name)},   {"x", display.x},
                    {"y", display.y},           {"width", display.width},         {"height", display.height},
                    {"refreshHz", display.refreshHz}, {"primary", display.primary}});
  return jsonResponse(dump({{"displays", std::move(list)}}));
}

QHttpServerResponse ControlServer::Impl::outputs(const QHttpServerRequest& request) {
  const json root = json::parse(request.body().toStdString(), nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded() || !root.is_object() || !root.contains("outputs") || !root["outputs"].is_array())
    return errorResponse(Status::BadRequest, "o pedido tem de ser {\"outputs\":[{\"display\":1,\"content\":\"fill\"}]}");

  // Valida tudo antes de mexer nas saídas atuais.
  const std::vector<DisplayInfo> known = listDisplays();
  std::vector<EngineConfig::OutputSpec> specs;
  for (const json& entry : root["outputs"]) {
    if (!entry.is_object() || !entry.contains("display") || !entry["display"].is_number_integer())
      return errorResponse(Status::BadRequest, "cada saída precisa de \"display\" (número do ecrã) e \"content\"");
    EngineConfig::OutputSpec spec;
    spec.display = entry["display"].get<int>();
    bool exists = false;
    for (const DisplayInfo& display : known) exists = exists || display.index == spec.display;
    if (!exists) return errorResponse(Status::UnprocessableEntity, "o ecrã " + std::to_string(spec.display) + " não existe");
    if (entry.contains("content") && !entry["content"].is_string()) return errorResponse(Status::BadRequest, "\"content\" tem de ser texto");
    try {
      spec.content = contentFromName(entry.value("content", std::string("fill")));
    } catch (const std::invalid_argument& e) {
      return errorResponse(Status::UnprocessableEntity, e.what());
    }
    for (const EngineConfig::OutputSpec& other : specs)
      if (other.display == spec.display) return errorResponse(Status::UnprocessableEntity, "o ecrã " + std::to_string(spec.display) + " está repetido");
    specs.push_back(spec);
  }

  BuiltOutputs built = buildOutputs(*gpu, specs);
  if (!built.problems.empty()) return errorResponse(Status::InternalServerError, built.problems.front());
  loop->setOutputs(std::move(built.outputs));
  if (!saveOutputs(settingsFile, specs)) logLine("não consegui gravar as saídas em definicoes.json");
  logLine("saídas aplicadas: " + std::to_string(specs.size()));
  return jsonResponse(dump({{"ok", true}}));
}

QHttpServerResponse ControlServer::Impl::program(const QHttpServerRequest& request) {
  bool ok = false;
  int width = request.query().queryItemValue(QStringLiteral("width")).toInt(&ok);
  if (!ok) width = 480;
  const std::vector<std::uint8_t> png = loop->programPng(width);
  if (png.empty()) return errorResponse(Status::ServiceUnavailable, "não consegui obter a imagem do programa");
  return QHttpServerResponse(QByteArrayLiteral("image/png"), QByteArray(reinterpret_cast<const char*>(png.data()), static_cast<qsizetype>(png.size())));
}

ControlServer::ControlServer() : impl_(std::make_unique<Impl>()) {}

ControlServer::~ControlServer() {
  for (QWebSocket* client : impl_->clients) client->disconnect();
  qDeleteAll(impl_->clients);
}

bool ControlServer::listen(int port, QString* error) {
  auto tcp = std::make_unique<QTcpServer>();
  if (!tcp->listen(QHostAddress::LocalHost, static_cast<quint16>(port))) {
    if (error) *error = QStringLiteral("a porta %1 já está em uso (%2)").arg(port).arg(tcp->errorString());
    return false;
  }
  if (!impl_->sockets.listen(QHostAddress::LocalHost, static_cast<quint16>(port + 1))) {
    if (error) *error = QStringLiteral("a porta %1 já está em uso (%2)").arg(port + 1).arg(impl_->sockets.errorString());
    return false;
  }
  if (!impl_->http.bind(tcp.get())) {
    if (error) *error = QStringLiteral("não consegui ligar o servidor HTTP à porta %1").arg(port);
    return false;
  }
  tcp.release();  // o servidor HTTP ficou com ele
  return true;
}

void ControlServer::attach(GpuDevice& gpu, FrameLoop& loop, SceneLibrary& library, const std::filesystem::path& workspace) {
  Impl* s = impl_.get();
  s->gpu = &gpu;
  s->loop = &loop;
  s->library = &library;
  s->settingsFile = workspace / "definicoes.json";

  using Method = QHttpServerRequest::Method;
  s->http.route(QStringLiteral("/api/state"), Method::Get, [s] { return jsonResponse(statusJson(s->loop->status())); });
  s->http.route(QStringLiteral("/api/scenes"), Method::Get, [s] { return s->scenes(); });
  s->http.route(QStringLiteral("/api/displays"), Method::Get, [s] { return s->displays(); });
  s->http.route(QStringLiteral("/api/program.png"), Method::Get, [s](const QHttpServerRequest& request) { return s->program(request); });
  s->http.route(QStringLiteral("/api/playout"), Method::Post, [s](const QHttpServerRequest& request) { return s->playout(request); });
  s->http.route(QStringLiteral("/api/outputs"), Method::Post, [s](const QHttpServerRequest& request) { return s->outputs(request); });
  s->http.route(QStringLiteral("/api/clear"), Method::Post, [s] {
    if (!s->loop->submit({Command::Type::ClearAll})) return errorResponse(Status::ServiceUnavailable, "pedidos demais ao mesmo tempo; repita");
    return jsonResponse(dump({{"ok", true}}));
  });
  s->http.route(QStringLiteral("/api/shutdown"), Method::Post, [] {
    logLine("fecho pedido pela API");
    QTimer::singleShot(100, qApp, [] { QCoreApplication::exit(0); });  // dá tempo à resposta de sair
    return jsonResponse(dump({{"ok", true}}));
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
