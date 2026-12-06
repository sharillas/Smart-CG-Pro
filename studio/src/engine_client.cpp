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
    if (event.value(QStringLiteral("event")).toString() != QLatin1String("state")) return;
    state_ = event;
    Q_EMIT stateChanged(state_);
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
