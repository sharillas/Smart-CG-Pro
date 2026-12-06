#pragma once

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QWebSocket>

#include <functional>

// A ligação do Studio ao motor: comandos por HTTP, estado por WebSocket. Volta a ligar-se sozinha.
class EngineClient : public QObject {
  Q_OBJECT
 public:
  explicit EngineClient(int port = 5700, QObject* parent = nullptr);

  // Quanto se espera pela resposta a um pedido, em milissegundos. Aplicar saídas pode abrir uma placa SDI,
  // o que demora segundos; os outros pedidos respondem logo.
  static int timeoutFor(const QString& path);

  int port() const { return port_; }
  bool connected() const { return connected_; }
  QJsonObject state() const { return state_; }

  void play(const QString& scene, int layer, const QMap<QString, QString>& fields);  // layer 0 = a da cena
  void stop(int layer);
  void clearAll();
  void setOutputs(const QJsonArray& outputs);
  void shutdown();
  void requestScenes();
  void requestDisplays();
  void requestSdi();      // as placas SDI que o motor vê
  void requestOutputs();  // as saídas tal como foram pedidas (com o keyer e a fila das placas)
  void requestProgram(int width);  // falha em silêncio: é pedida várias vezes por segundo

 Q_SIGNALS:
  void connectedChanged(bool connected);
  void stateChanged(const QJsonObject& state);
  void scenesReceived(const QJsonArray& scenes);
  void displaysReceived(const QJsonArray& displays);
  void sdiReceived(const QJsonObject& sdi);
  void outputsReceived(const QJsonArray& outputs);
  void programReceived(const QImage& image);
  void outputsApplied();
  void requestFailed(const QString& message);

 private:
  QNetworkReply* send(const QString& path, const QJsonObject* body);
  void watch(QNetworkReply* reply, std::function<void(const QByteArray&)> onSuccess, bool quiet = false);
  void setConnected(bool connected);
  void openSocket();

  int port_;
  QNetworkAccessManager http_;
  QWebSocket socket_;
  QTimer reconnect_;
  bool connected_ = false;
  bool programPending_ = false;
  QJsonObject state_;
};
