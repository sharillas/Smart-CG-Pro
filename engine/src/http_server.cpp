#include "http_server.h"

#include <nlohmann/json.hpp>

#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>

#include <exception>
#include <memory>
#include <string_view>

namespace smartcg {

HttpReply httpError(int status, const std::string& message) {
  const nlohmann::json body = {{"error", message}};
  return {status, "application/json", QByteArray::fromStdString(body.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace))};
}

HttpServer::HttpServer() {
  QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this] {
    while (QTcpSocket* socket = server_.nextPendingConnection()) {
      auto buffer = std::make_shared<QByteArray>();
      auto answered = std::make_shared<bool>(false);
      QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
      QTimer::singleShot(10000, socket, [socket] { socket->abort(); });  // ninguém fica pendurado numa ligação

      QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket, buffer, answered] {
        if (*answered) return;
        buffer->append(socket->readAll());
        HttpRequest request;
        HttpReply reply;
        switch (parseHttpRequest(std::string_view(buffer->constData(), static_cast<std::size_t>(buffer->size())), request)) {
          case HttpParse::Incomplete:
            return;
          case HttpParse::Bad:
            reply = httpError(400, "o pedido não é HTTP válido");
            break;
          case HttpParse::TooLarge:
            reply = httpError(413, "o pedido é grande demais");
            break;
          case HttpParse::Complete:
            reply = dispatch(request);
            break;
        }
        *answered = true;
        socket->write(QByteArray::fromStdString(httpResponseHead(reply.status, reply.contentType.toStdString(), static_cast<std::size_t>(reply.body.size()))));
        socket->write(reply.body);
        socket->disconnectFromHost();
      });
    }
  });
}

bool HttpServer::listen(int port, QString* error) {
  if (server_.listen(QHostAddress::LocalHost, static_cast<quint16>(port))) return true;
  if (error) *error = server_.errorString();
  return false;
}

void HttpServer::close() { server_.close(); }

void HttpServer::route(const std::string& method, const std::string& path, Handler handler) { routes_[{method, path}] = std::move(handler); }

void HttpServer::setFallback(Handler handler) { fallback_ = std::move(handler); }

HttpReply HttpServer::dispatch(const HttpRequest& request) const {
  // Uma página web aberta nesta máquina não pode comandar o motor.
  if (!httpOriginIsLocal(request) || request.method == "OPTIONS") return httpError(403, "pedido recusado: vem de uma página web de fora desta máquina");
  if (request.method == "POST" && !request.body.empty()) {
    const auto type = request.headers.find("content-type");
    if (type == request.headers.end() || !type->second.starts_with("application/json"))
      return httpError(415, "o corpo do pedido tem de ser JSON (Content-Type: application/json)");
  }
  try {
    const auto found = routes_.find({request.method, request.path});
    if (found != routes_.end()) return found->second(request);
    if (fallback_) return fallback_(request);
  } catch (const std::exception& e) {
    return httpError(500, std::string("erro interno: ") + e.what());
  } catch (...) {
    return httpError(500, "erro interno");
  }
  for (const auto& [key, handler] : routes_)
    if (key.second == request.path) return httpError(405, "este caminho não aceita " + request.method);
  return httpError(404, "não existe " + request.path);
}

}  // namespace smartcg
