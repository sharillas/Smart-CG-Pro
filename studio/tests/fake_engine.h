#pragma once

// Um motor a fingir, para testar o cliente do Studio sem gráfica: responde a tudo com {"ok":true},
// guarda o último pedido e envia pelo WebSocket os estados que lhe mandarem.

#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QTcpServer>
#include <QTest>
#include <QWebSocket>
#include <QWebSocketServer>

#include <memory>

class FakeEngine {
 public:
  // port 0: escolhe duas portas livres seguidas (REST e WebSocket).
  explicit FakeEngine(int port = 0) {
    using Method = QHttpServerRequest::Method;
    http_.route(QStringLiteral("/api/<arg>"), Method::Get | Method::Post, [this](const QString&, const QHttpServerRequest& request) {
      lastPath_ = request.url().path();
      lastBody_ = QJsonDocument::fromJson(request.body()).object();
      requests_++;
      if (failStatus_ != 0) {
        const auto status = static_cast<QHttpServerResponder::StatusCode>(failStatus_);
        failStatus_ = 0;
        return QHttpServerResponse(QByteArrayLiteral("application/json"), failBody_, status);
      }
      if (lastPath_ == QLatin1String("/api/scenes"))
        return QHttpServerResponse(QByteArrayLiteral("application/json"),
                                   QByteArrayLiteral(R"({"scenes":[{"id":"oraculo","name":"Oráculo","defaultLayer":10,"fields":[]}]})"));
      if (lastPath_ == QLatin1String("/api/displays"))
        return QHttpServerResponse(QByteArrayLiteral("application/json"),
                                   QByteArrayLiteral(R"({"displays":[{"index":1,"name":"A","width":1920,"height":1080,"refreshHz":50,"primary":true}]})"));
      return QHttpServerResponse(QByteArrayLiteral("application/json"), QByteArrayLiteral(R"({"ok":true})"));
    });

    for (int attempt = 0; attempt < 50 && port_ == 0; attempt++) {
      auto tcp = std::make_unique<QTcpServer>();
      if (!tcp->listen(QHostAddress::LocalHost, static_cast<quint16>(port))) continue;
      const int candidate = tcp->serverPort();
      if (!sockets_.listen(QHostAddress::LocalHost, static_cast<quint16>(candidate + 1))) continue;
      if (http_.bind(tcp.get())) {
        tcp.release();
        port_ = candidate;
      }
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

  // O próximo pedido é recusado com este código e este corpo.
  void failNextWith(int status, const char* body) {
    failStatus_ = status;
    failBody_ = body;
  }

  bool waitForRequest(int milliseconds) {
    const int before = requests_;
    return QTest::qWaitFor([&] { return requests_ > before; }, milliseconds) || requests_ > 0;
  }
  QString lastPath() const { return lastPath_; }
  const QJsonObject lastBody() const { return lastBody_; }

 private:
  QHttpServer http_;
  QWebSocketServer sockets_{QStringLiteral("motor a fingir"), QWebSocketServer::NonSecureMode};
  QList<QWebSocket*> clients_;
  QStringList pending_;
  int port_ = 0;
  int requests_ = 0;
  int failStatus_ = 0;
  QByteArray failBody_;
  QString lastPath_;
  QJsonObject lastBody_;
};
