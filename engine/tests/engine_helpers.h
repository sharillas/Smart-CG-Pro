#pragma once

// Ajudas dos testes do motor. ENGINE_EXE (caminho do executável) e EXEMPLOS_DIR vêm do CMake.

#include <doctest/doctest.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "alloc_counter.h"
#include "helpers.h"

// Espera até a condição ser verdadeira, deixando o Qt trabalhar. false se o tempo acabar.
template <class Condition>
bool waitUntil(Condition&& condition, double seconds) {
  QElapsedTimer timer;
  timer.start();
  while (!condition()) {
    if (timer.elapsed() > static_cast<qint64>(seconds * 1000)) return false;
    QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    QThread::msleep(5);
  }
  return true;
}

// Uma pasta de trabalho temporária, apagada no fim.
class TempWorkspace {
 public:
  TempWorkspace() { REQUIRE(dir_.isValid()); }
  std::filesystem::path path() const { return std::filesystem::path(dir_.path().toStdWString()); }
  QString qpath() const { return dir_.path(); }

  void write(const std::string& relative, const std::string& text) {
    const std::filesystem::path file = path() / relative;
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
  }
  std::string read(const std::string& relative) const {
    std::ifstream in(path() / relative, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
  }
  void copyExample() {
    std::filesystem::create_directories(path() / "cenas");
    std::filesystem::copy(std::filesystem::path(EXEMPLOS_DIR) / "cenas", path() / "cenas", std::filesystem::copy_options::recursive);
  }

 private:
  QTemporaryDir dir_;
};

inline QString tempDir() {
  static QTemporaryDir dir;
  return dir.path();
}

struct HttpResult {
  int status = 0;
  QByteArray body;
};

// Liga-se ao WebSocket do motor e guarda os eventos recebidos.
class WebSocketProbe {
 public:
  explicit WebSocketProbe(int port) {
    QObject::connect(&socket_, &QWebSocket::textMessageReceived, &socket_,
                     [this](const QString& message) { events_.append(QJsonDocument::fromJson(message.toUtf8()).object()); });
    socket_.setProxy(QNetworkProxy::NoProxy);
    socket_.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(port)));
    REQUIRE(waitUntil([this] { return socket_.state() == QAbstractSocket::ConnectedState; }, 5.0));
  }
  // Algum evento recebido (antes ou durante a espera) satisfaz a condição?
  template <class Predicate>
  bool waitForEvent(Predicate&& predicate, double seconds) {
    return waitUntil(
        [&] {
          for (const QJsonObject& event : events_)
            if (predicate(event)) return true;
          return false;
        },
        seconds);
  }
  qsizetype count() const { return events_.size(); }

 private:
  QWebSocket socket_;
  QList<QJsonObject> events_;
};

// Corre o motor com estes argumentos até ele sair e devolve o código de saída (-1 se não sair).
inline int runEngineProcess(const QStringList& args, QByteArray* output = nullptr) {
  QProcess process;
  process.setProcessChannelMode(QProcess::MergedChannels);
  process.start(QStringLiteral(ENGINE_EXE), args);
  if (!process.waitForFinished(20000)) {
    process.kill();
    process.waitForFinished(2000);
    return -1;
  }
  if (output) *output = process.readAll();
  return process.exitCode();
}

// O motor completo, lançado como processo: render por software, saída simulada, porta livre e pasta
// de trabalho temporária com a cena de exemplo.
class EngineUnderTest {
 public:
  EngineUnderTest() {
    manager_.setProxy(QNetworkProxy::NoProxy);
    workspace_.copyExample();
    port_ = freePort();
    start({"--output", "null:50"});
  }
  ~EngineUnderTest() { stop(); }

  int port() const { return port_; }

  HttpResult get(const QString& path) { return request(path, nullptr); }
  HttpResult post(const QString& path, const QByteArray& body) { return request(path, &body); }
  HttpResult post(const QString& path, const char* body) { return post(path, QByteArray(body)); }
  HttpResult post(const QString& path, const std::string& body) { return post(path, QByteArray::fromStdString(body)); }
  HttpResult post(const QString& path, const QString& body) { return post(path, body.toUtf8()); }
  QJsonObject getJson(const QString& path) { return QJsonDocument::fromJson(get(path).body).object(); }

  std::string read(const std::string& relative) const { return workspace_.read(relative); }
  void write(const std::string& relative, const std::string& text) { workspace_.write(relative, text); }

  WebSocketProbe openWebSocket() { return WebSocketProbe(port_ + 1); }

  QString stateOf(int layer) {
    const QJsonArray layers = getJson("/api/state")["layers"].toArray();
    for (const auto& entry : layers)
      if (entry.toObject()["layer"].toInt() == layer) return entry.toObject()["state"].toString();
    return QString();
  }
  void waitForState(int layer, const char* state) {
    const bool reached = waitUntil([&] { return stateOf(layer) == QLatin1String(state); }, 5.0);
    if (!reached) FAIL("a camada " << layer << " não chegou ao estado " << state);
  }
  void waitForEmpty() {
    const bool empty = waitUntil([&] { return getJson("/api/state")["layers"].toArray().isEmpty(); }, 5.0);
    if (!empty) FAIL("as camadas não ficaram vazias");
  }

  std::filesystem::path workspacePath() const { return workspace_.path(); }

  // Pede o fecho pela API e devolve o código de saída do processo (-1 se não sair).
  int shutdownAndWait() {
    post("/api/shutdown", "");
    return process_.waitForFinished(5000) ? process_.exitCode() : -1;
  }

  // Volta a lançar o motor (depois de ele ter saído) na mesma pasta de trabalho, sem --output.
  void startAgain() { start({}); }
  void startWith(const QStringList& extra) { start(extra); }

  // Envia bytes tal e qual para a porta da API e devolve a resposta inteira (até o motor fechar a ligação).
  QByteArray rawRequest(const QByteArray& bytes) {
    QTcpSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    socket.connectToHost(QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port_));
    if (!socket.waitForConnected(3000)) return QByteArray();
    socket.write(bytes);
    QByteArray response;
    while (socket.waitForReadyRead(3000)) response += socket.readAll();
    response += socket.readAll();
    return response;
  }

  // Fecha o motor a bem e volta a lançá-lo na mesma pasta de trabalho, sem --output.
  void restart() {
    stop();
    start({});
  }
  // Mata o motor à força (como uma falha) e volta a lançá-lo.
  void killAndRestart() {
    process_.kill();
    process_.waitForFinished(5000);
    start({});
  }

 private:
  static int freePort() {
    for (int attempt = 0; attempt < 50; attempt++) {
      QTcpServer first, second;
      if (!first.listen(QHostAddress::LocalHost, 0)) continue;
      const int port = first.serverPort();
      if (port < 65535 && second.listen(QHostAddress::LocalHost, static_cast<quint16>(port + 1))) return port;
    }
    FAIL("não encontrei duas portas livres seguidas");
    return 0;
  }

  void start(const QStringList& extra) {
    QStringList args{"--workspace", workspace_.qpath(), "--port", QString::number(port_), "--warp"};
    args += extra;
    process_.setProcessChannelMode(QProcess::MergedChannels);
    process_.start(QStringLiteral(ENGINE_EXE), args);
    REQUIRE(process_.waitForStarted(5000));
    const bool up = waitUntil([&] { return process_.state() != QProcess::Running || get("/api/state").status == 200; }, 20.0);
    if (!up || process_.state() != QProcess::Running) FAIL("o motor não arrancou: " << process_.readAll().toStdString());
  }

  void stop() {
    if (process_.state() == QProcess::NotRunning) return;
    post("/api/shutdown", "");
    if (!process_.waitForFinished(5000)) {
      process_.kill();
      process_.waitForFinished(2000);
    }
  }

  HttpResult request(const QString& path, const QByteArray* body) {
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(port_).arg(path)));
    req.setTransferTimeout(5000);
    QNetworkReply* reply = nullptr;
    if (body) {
      req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
      reply = manager_.post(req, *body);
    } else {
      reply = manager_.get(req);
    }
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    HttpResult result{reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply->readAll()};
    reply->deleteLater();
    return result;
  }

  TempWorkspace workspace_;
  QNetworkAccessManager manager_;
  QProcess process_;
  int port_ = 0;
};
