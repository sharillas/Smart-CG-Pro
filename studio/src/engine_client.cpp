#include "engine_client.h"

#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

EngineClient::EngineClient(int port, QObject* parent) : QObject(parent), port_(port) {
  http_.setProxy(QNetworkProxy::NoProxy);
  socket_.setProxy(QNetworkProxy::NoProxy);

  connect(&socket_, &QWebSocket::connected, this, [this] { setConnected(true); });
  connect(&socket_, &QWebSocket::disconnected, this, [this] { setConnected(false); });
  connect(&socket_, &QWebSocket::textMessageReceived, this, [this](const QString& message) {
    const QJsonObject event = QJsonDocument::fromJson(message.toUtf8()).object();
    const QString kind = event.value(QStringLiteral("event")).toString();
    if (kind == QLatin1String("state")) {
      state_ = event;
      Q_EMIT stateChanged(state_);
    } else if (kind == QLatin1String("rundown")) {
      acceptRundown(event);
    }
  });

  // O motor pode ainda estar a arrancar, ou ter sido relançado pela guarda: tenta de segundo a segundo.
  connect(&reconnect_, &QTimer::timeout, this, [this] {
    if (socket_.state() == QAbstractSocket::UnconnectedState) openSocket();
  });
  reconnect_.start(1000);
  openSocket();
}

void EngineClient::openSocket() { socket_.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(port_ + 1))); }

void EngineClient::setConnected(bool connected) {
  if (connected_ == connected) return;
  connected_ = connected;
  if (!connected) rundownRevision_ = -1;  // um motor relançado recomeça a contagem das revisões
  Q_EMIT connectedChanged(connected);
}

int EngineClient::timeoutFor(const QString& path) { return path.startsWith(QLatin1String("/api/outputs")) ? 20000 : 3000; }

QNetworkReply* EngineClient::send(const QString& path, const QJsonObject* body) {
  QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(port_).arg(path)));
  request.setTransferTimeout(timeoutFor(path));
  if (!body) return http_.get(request);
  request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
  return http_.post(request, QJsonDocument(*body).toJson(QJsonDocument::Compact));
}

void EngineClient::watch(QNetworkReply* reply, std::function<void(const QByteArray&)> onSuccess, bool quiet) {
  connect(reply, &QNetworkReply::finished, this, [this, reply, onSuccess = std::move(onSuccess), quiet] {
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (status >= 200 && status < 300) {
      if (onSuccess) onSuccess(body);
      return;
    }
    if (quiet) return;
    const QString reason = QJsonDocument::fromJson(body).object().value(QStringLiteral("error")).toString();
    if (!reason.isEmpty()) Q_EMIT requestFailed(reason);
    else if (status == 0) Q_EMIT requestFailed(QStringLiteral("O motor não respondeu. Se acabou de arrancar, tente outra vez daqui a pouco."));
    else Q_EMIT requestFailed(QStringLiteral("O motor recusou o pedido (código %1).").arg(status));
  });
}

void EngineClient::play(const QString& scene, int layer, const QMap<QString, QString>& fields) {
  QJsonObject values;
  for (auto it = fields.begin(); it != fields.end(); ++it) values.insert(it.key(), it.value());
  QJsonObject body{{"command", "play"}, {"scene", scene}, {"fields", values}};
  if (layer > 0) body.insert(QStringLiteral("layer"), layer);
  watch(send(QStringLiteral("/api/playout"), &body), nullptr);
}

void EngineClient::stop(int layer) {
  const QJsonObject body{{"command", "stop"}, {"layer", layer}};
  watch(send(QStringLiteral("/api/playout"), &body), nullptr);
}

void EngineClient::clearAll() {
  const QJsonObject body;
  watch(send(QStringLiteral("/api/clear"), &body), nullptr);
}

void EngineClient::setOutputs(const QJsonArray& outputs) {
  const QJsonObject body{{"outputs", outputs}};
  watch(send(QStringLiteral("/api/outputs"), &body), [this](const QByteArray&) { Q_EMIT outputsApplied(); });
}

void EngineClient::shutdown() {
  const QJsonObject body;
  watch(send(QStringLiteral("/api/shutdown"), &body), nullptr, /*quiet=*/true);
}

void EngineClient::requestScenes() {
  watch(send(QStringLiteral("/api/scenes"), nullptr),
        [this](const QByteArray& body) { Q_EMIT scenesReceived(QJsonDocument::fromJson(body).object().value(QStringLiteral("scenes")).toArray()); });
}

void EngineClient::requestDisplays() {
  watch(send(QStringLiteral("/api/displays"), nullptr),
        [this](const QByteArray& body) { Q_EMIT displaysReceived(QJsonDocument::fromJson(body).object().value(QStringLiteral("displays")).toArray()); });
}

void EngineClient::requestSdi() {
  watch(send(QStringLiteral("/api/sdi"), nullptr), [this](const QByteArray& body) { Q_EMIT sdiReceived(QJsonDocument::fromJson(body).object()); });
}

// As páginas pedem isto de tempos a tempos; um motor que não responde não deve encher o ecrã de avisos.
void EngineClient::requestLinks() {
  watch(send(QStringLiteral("/api/links"), nullptr), [this](const QByteArray& body) { Q_EMIT linksReceived(QJsonDocument::fromJson(body).object()); }, true);
}

void EngineClient::requestData() {
  watch(send(QStringLiteral("/api/data"), nullptr), [this](const QByteArray& body) { Q_EMIT dataReceived(QJsonDocument::fromJson(body).object()); }, true);
}

void EngineClient::requestMos() {
  watch(send(QStringLiteral("/api/mos"), nullptr), [this](const QByteArray& body) { Q_EMIT mosReceived(QJsonDocument::fromJson(body).object()); }, true);
}

void EngineClient::reloadMos() {
  const QJsonObject body{{QStringLiteral("command"), QStringLiteral("reload")}};
  watch(send(QStringLiteral("/api/mos"), &body), [this](const QByteArray& reply) { Q_EMIT mosReceived(QJsonDocument::fromJson(reply).object()); });
}

void EngineClient::requestInput() {
  watch(send(QStringLiteral("/api/input"), nullptr), [this](const QByteArray& body) { Q_EMIT inputReceived(QJsonDocument::fromJson(body).object()); }, true);
}

void EngineClient::openInput(int device, qint64 persistentId) {
  const QJsonObject body{{QStringLiteral("input"), QJsonObject{{QStringLiteral("device"), device}, {QStringLiteral("id"), persistentId}}}};
  watch(send(QStringLiteral("/api/input"), &body), [this](const QByteArray& reply) { Q_EMIT inputReceived(QJsonDocument::fromJson(reply).object()); });
}

void EngineClient::closeInput() {
  const QJsonObject body{{QStringLiteral("input"), QJsonValue(QJsonValue::Null)}};
  watch(send(QStringLiteral("/api/input"), &body), [this](const QByteArray& reply) { Q_EMIT inputReceived(QJsonDocument::fromJson(reply).object()); });
}

void EngineClient::reloadLinks() {
  const QJsonObject body{{QStringLiteral("command"), QStringLiteral("reload")}};
  watch(send(QStringLiteral("/api/links"), &body), [this](const QByteArray& reply) { Q_EMIT linksReceived(QJsonDocument::fromJson(reply).object()); });
}

void EngineClient::reloadData() {
  const QJsonObject body{{QStringLiteral("command"), QStringLiteral("reload")}};
  watch(send(QStringLiteral("/api/data"), &body), [this](const QByteArray& reply) { Q_EMIT dataReceived(QJsonDocument::fromJson(reply).object()); });
}

void EngineClient::requestOutputs() {
  watch(send(QStringLiteral("/api/outputs"), nullptr),
        [this](const QByteArray& body) { Q_EMIT outputsReceived(QJsonDocument::fromJson(body).object().value(QStringLiteral("outputs")).toArray()); });
}

void EngineClient::requestProgram(int width) {
  if (programPending_) return;  // o pedido anterior ainda não voltou
  programPending_ = true;
  QNetworkReply* reply = send(QStringLiteral("/api/program.png?width=%1").arg(width), nullptr);
  connect(reply, &QNetworkReply::finished, this, [this] { programPending_ = false; });
  watch(reply,
        [this](const QByteArray& body) {
          const QImage image = QImage::fromData(body, "PNG");
          if (!image.isNull()) Q_EMIT programReceived(image);
        },
        /*quiet=*/true);
}

void EngineClient::requestScope(const QString& mode, int width) {
  if (scopePending_) return;
  scopePending_ = true;
  QNetworkReply* reply = send(QStringLiteral("/api/scope.png?mode=%1&width=%2").arg(mode).arg(width), nullptr);
  connect(reply, &QNetworkReply::finished, this, [this] { scopePending_ = false; });
  watch(reply,
        [this](const QByteArray& body) {
          const QImage image = QImage::fromData(body, "PNG");
          if (!image.isNull()) Q_EMIT scopeReceived(image);
        },
        /*quiet=*/true);
}

void EngineClient::requestRundown() {
  watch(send(QStringLiteral("/api/rundown"), nullptr), [this](const QByteArray& body) { acceptRundown(QJsonDocument::fromJson(body).object()); });
}

// O alinhamento chega pelo WebSocket e, a pedido, por HTTP: uma resposta que se atrase não pode pôr um
// alinhamento antigo por cima de um mais recente.
void EngineClient::acceptRundown(const QJsonObject& rundown) {
  const QJsonValue revision = rundown.value(QStringLiteral("revision"));
  if (revision.isDouble()) {
    if (revision.toInteger() < rundownRevision_) return;
    rundownRevision_ = revision.toInteger();
  }
  rundown_ = rundown;
  Q_EMIT rundownChanged(rundown_);
}

void EngineClient::requestProjects() {
  watch(send(QStringLiteral("/api/projects"), nullptr), [this](const QByteArray& body) { Q_EMIT projectsReceived(QJsonDocument::fromJson(body).object()); });
}

void EngineClient::rundownCommand(const QJsonObject& body, Reply onDone) {
  queue_.append({QStringLiteral("/api/rundown"), body, std::move(onDone)});
  sendNext();
}

void EngineClient::projectsCommand(const QJsonObject& body, Reply onDone) {
  queue_.append({QStringLiteral("/api/projects"), body, std::move(onDone)});
  sendNext();
}

void EngineClient::sendNext() {
  if (sending_ || queue_.isEmpty()) return;
  sending_ = true;
  const Queued next = queue_.takeFirst();
  QNetworkReply* reply = send(next.path, &next.body);
  connect(reply, &QNetworkReply::finished, this, [this, reply, onDone = next.onDone] {
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QJsonObject body = QJsonDocument::fromJson(reply->readAll()).object();
    sending_ = false;
    if (status >= 200 && status < 300) {
      if (onDone) onDone(body);
    } else if (status == 0) {
      // O motor não respondeu: o que estava à espera já não faz sentido quando ele voltar.
      queue_.clear();
      Q_EMIT requestFailed(QStringLiteral("O motor não respondeu. Se acabou de arrancar, tente outra vez daqui a pouco."));
    } else {
      const QString reason = body.value(QStringLiteral("error")).toString();
      Q_EMIT requestFailed(reason.isEmpty() ? QStringLiteral("O motor recusou o pedido (código %1).").arg(status) : reason);
    }
    sendNext();
    if (!sending_ && queue_.isEmpty()) Q_EMIT commandsIdle();
  });
}

void EngineClient::requestScene(const QString& id, Reply onDone) {
  watch(send(QStringLiteral("/api/scene?id=%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(id))), nullptr), [onDone = std::move(onDone)](const QByteArray& body) {
    if (onDone) onDone(QJsonDocument::fromJson(body).object());
  });
}

void EngineClient::requestPresets(Reply onDone) {
  watch(send(QStringLiteral("/api/presets"), nullptr), [onDone = std::move(onDone)](const QByteArray& body) {
    if (onDone) onDone(QJsonDocument::fromJson(body).object());
  });
}

void EngineClient::importMedia(const QString& scene, const QString& file, Reply onDone) {
  const QJsonObject body{{"scene", scene}, {"file", file}};
  watch(send(QStringLiteral("/api/media"), &body), [onDone = std::move(onDone)](const QByteArray& reply) {
    if (onDone) onDone(QJsonDocument::fromJson(reply).object());
  });
}

void EngineClient::requestMedia(Reply onDone) {
  watch(send(QStringLiteral("/api/media"), nullptr), [onDone = std::move(onDone)](const QByteArray& body) {
    if (onDone) onDone(QJsonDocument::fromJson(body).object());
  }, /*quiet=*/true);
}

void EngineClient::sceneCommand(const QJsonObject& body, Reply onDone) {
  queue_.append({QStringLiteral("/api/scenes"), body, std::move(onDone)});
  sendNext();
}

void EngineClient::editorShow(const QJsonObject& body, Reply onDone, Refusal onRefused) {
  editorNext_ = {body, std::move(onDone), std::move(onRefused), true};
  sendEditor();
}

void EngineClient::editorClear() { editorShow(QJsonObject{{"command", "clear"}}); }

void EngineClient::sendEditor() {
  if (editorBusy_ || !editorNext_.waiting) return;
  editorBusy_ = true;
  const EditorRequest request = std::move(editorNext_);
  editorNext_ = {};
  QNetworkReply* reply = send(QStringLiteral("/api/editor"), &request.body);
  connect(reply, &QNetworkReply::finished, this, [this, reply, request] {
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QJsonObject body = QJsonDocument::fromJson(reply->readAll()).object();
    editorBusy_ = false;
    if (status >= 200 && status < 300) {
      if (request.onDone) request.onDone(body);
    } else if (request.onRefused) {
      const QString reason = body.value(QStringLiteral("error")).toString();
      request.onRefused(status == 0 ? QStringLiteral("O motor não respondeu.") : reason.isEmpty() ? QStringLiteral("O motor recusou a cena (código %1).").arg(status) : reason);
    }
    sendEditor();
  });
}
