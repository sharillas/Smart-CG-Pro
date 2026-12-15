#pragma once

// Um motor a fingir, para testar o cliente do Studio sem gráfica: responde a tudo com {"ok":true},
// guarda o último pedido e envia pelo WebSocket os estados que lhe mandarem.

#include <QBuffer>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QTest>
#include <QWebSocket>
#include <QWebSocketServer>

#include <memory>

#include "http_server.h"

class FakeEngine {
 public:
  // port 0: escolhe duas portas livres seguidas (REST e WebSocket).
  explicit FakeEngine(int port = 0) {
    http_.setFallback([this](const smartcg::HttpRequest& request) {
      lastPath_ = QString::fromStdString(request.path);
      lastBody_ = QJsonDocument::fromJson(QByteArray::fromStdString(request.body)).object();
      if (request.method == "POST") {
        lastPostBody_ = lastBody_;
        posts_.append({lastPath_, lastBody_});
      }
      requests_++;
      if (failStatus_ != 0) {
        const int status = failStatus_;
        failStatus_ = 0;
        return smartcg::HttpReply{status, "application/json", failBody_};
      }
      if (lastPath_ == QLatin1String("/api/scenes")) return smartcg::HttpReply{200, "application/json", request.method == "GET" ? scenesBody_ : scenesReply_};
      if (lastPath_ == QLatin1String("/api/scene")) {
        const QString id = QString::fromStdString(smartcg::httpQueryValue(request.query, "id"));
        if (!sceneTexts_.contains(id)) return smartcg::HttpReply{404, "application/json", R"({"error":"essa cena não existe"})"};
        return smartcg::HttpReply{200, "application/json", sceneTexts_.value(id)};
      }
      if (lastPath_ == QLatin1String("/api/media")) return smartcg::HttpReply{200, "application/json", request.method == "GET" ? mediaBody_ : mediaReply_};
      if (lastPath_ == QLatin1String("/api/presets")) return smartcg::HttpReply{200, "application/json", presetsBody_};
      if (lastPath_ == QLatin1String("/api/editor")) return smartcg::HttpReply{200, "application/json", editorReply_};
      if (lastPath_ == QLatin1String("/api/rundown")) return smartcg::HttpReply{200, "application/json", request.method == "GET" ? rundownBody_ : rundownReply_};
      if (lastPath_ == QLatin1String("/api/projects")) return smartcg::HttpReply{200, "application/json", request.method == "GET" ? projectsBody_ : projectsReply_};
      if (lastPath_ == QLatin1String("/api/displays"))
        return smartcg::HttpReply{200, "application/json", R"({"displays":[{"index":1,"name":"A","width":1920,"height":1080,"refreshHz":50,"primary":true}]})"};
      if (lastPath_ == QLatin1String("/api/scope.png")) {
        scopeQueries_.append(QString::fromStdString(request.query));
        QImage image(8, 6, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        return smartcg::HttpReply{200, "image/png", png};
      }
      if (lastPath_ == QLatin1String("/api/sdi")) return smartcg::HttpReply{200, "application/json", sdiBody_};
      if (lastPath_ == QLatin1String("/api/outputs") && request.method == "GET")
        return smartcg::HttpReply{200, "application/json", outputsBody_};
      return smartcg::HttpReply{200, "application/json", R"({"ok":true})"};
    });

    for (int attempt = 0; attempt < 50 && port_ == 0; attempt++) {
      if (!http_.listen(port, nullptr)) continue;
      if (sockets_.listen(QHostAddress::LocalHost, static_cast<quint16>(http_.port() + 1))) port_ = http_.port();
      else http_.close();
    }
    QObject::connect(&sockets_, &QWebSocketServer::newConnection, &sockets_, [this] {
      while (QWebSocket* client = sockets_.nextPendingConnection()) {
        clients_.append(client);
        QObject::connect(client, &QWebSocket::disconnected, client, [this, client] { clients_.removeAll(client); });
        for (const QString& state : pending_) client->sendTextMessage(state);
        pending_.clear();
      }
    });
  }
  ~FakeEngine() {
    sockets_.close();
    for (QWebSocket* client : clients_) client->abort();
    qDeleteAll(clients_);
  }

  int port() const { return port_; }

  // Envia um estado aos clientes ligados; se ainda não houver nenhum, fica para o primeiro que se ligar.
  void pushState(const char* json) {
    const QString text = QString::fromUtf8(json);
    if (clients_.isEmpty()) pending_.append(text);
    for (QWebSocket* client : clients_) client->sendTextMessage(text);
  }

  void pushEvent(const QByteArray& json) { pushState(json.constData()); }
  // O que o motor a fingir responde em GET /api/scenes, /api/rundown e /api/projects, e aos POST dos dois últimos.
  void setScenes(const QByteArray& json) { scenesBody_ = json; }
  void setRundown(const QByteArray& json) { rundownBody_ = json; }
  // O editor: o que GET /api/scene?id=… devolve para cada cena, e as respostas a POST /api/scenes e /api/editor.
  void setMedia(const QByteArray& json) { mediaBody_ = json; }
  void setMediaReply(const QByteArray& json) { mediaReply_ = json; }
  void setPresets(const QByteArray& json) { presetsBody_ = json; }
  void setSceneText(const QString& id, const QByteArray& json) { sceneTexts_.insert(id, json); }
  void setScenesReply(const QByteArray& json) { scenesReply_ = json; }
  void setEditorReply(const QByteArray& json) { editorReply_ = json; }
  void setRundownReply(const QByteArray& json) { rundownReply_ = json; }
  void setProjects(const QByteArray& json) { projectsBody_ = json; }
  void setProjectsReply(const QByteArray& json) { projectsReply_ = json; }
  // Os corpos de todos os POST feitos a este caminho, pela ordem em que chegaram.
  QList<QJsonObject> posts(const QString& path) const {
    QList<QJsonObject> bodies;
    for (const auto& post : posts_)
      if (post.first == path) bodies.append(post.second);
    return bodies;
  }
  void clearPosts() { posts_.clear(); }
  // O próximo pedido é recusado com este código e este corpo.
  void failNextWith(int status, const char* body) {
    failStatus_ = status;
    failBody_ = body;
  }

  bool waitForRequest(int milliseconds) {
    const int before = requests_;
    return QTest::qWaitFor([&] { return requests_ > before; }, milliseconds) || requests_ > 0;
  }
  // O que o motor a fingir responde em GET /api/sdi e em GET /api/outputs.
  void setSdi(const char* json) { sdiBody_ = json; }
  void setOutputs(const char* json) { outputsBody_ = json; }

  // As consultas (mode=…&width=…) dos pedidos a GET /api/scope.png.
  QStringList scopeQueries() const { return scopeQueries_; }

  QString lastPath() const { return lastPath_; }
  const QJsonObject lastBody() const { return lastBody_; }
  const QJsonObject lastPostBody() const { return lastPostBody_; }  // o corpo do último POST, mesmo que já tenham chegado outros pedidos

 private:
  QStringList scopeQueries_;
  smartcg::HttpServer http_;
  QWebSocketServer sockets_{QStringLiteral("motor a fingir"), QWebSocketServer::NonSecureMode};
  QList<QWebSocket*> clients_;
  QStringList pending_;
  int port_ = 0;
  int requests_ = 0;
  int failStatus_ = 0;
  QByteArray failBody_;
  QByteArray sdiBody_ = R"({"available":false,"reason":"driver-missing","devices":[]})";
  QByteArray outputsBody_ = R"({"outputs":[]})";
  QByteArray scenesBody_ = R"({"scenes":[{"id":"oraculo","name":"Oráculo","defaultLayer":10,"fields":[]}]})";
  QByteArray scenesReply_ = R"({"ok":true,"id":"nova"})";
  QByteArray editorReply_ = R"({"ok":true,"width":1920,"height":1080,"nodes":[]})";
  QMap<QString, QByteArray> sceneTexts_;
  QByteArray mediaBody_ = R"({"ffmpeg":true,"jobs":[]})";
  QByteArray mediaReply_ = R"({"ok":true,"job":1})";
  QByteArray presetsBody_ = R"({"presets":[]})";
  QByteArray rundownBody_ = R"({"items":[],"cursor":"","lastTaken":"","onAir":[],"canUndo":false,"previewError":""})";
  QByteArray rundownReply_ = R"({"ok":true,"item":"i9"})";
  QByteArray projectsBody_ = R"({"projects":[],"open":{"project":"","rundown":""}})";
  QByteArray projectsReply_ = R"({"ok":true,"project":"novo","rundown":"alinhamento"})";
  QList<QPair<QString, QJsonObject>> posts_;
  QString lastPath_;
  QJsonObject lastBody_, lastPostBody_;
};
