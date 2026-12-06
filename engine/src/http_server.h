#pragma once

#include <smartcg/core/http.h>

#include <QByteArray>
#include <QString>
#include <QTcpServer>

#include <functional>
#include <map>
#include <string>
#include <utility>

namespace smartcg {

struct HttpReply {
  int status = 200;
  QByteArray contentType = "application/json";
  QByteArray body;
};

// Servidor HTTP mínimo, só em 127.0.0.1: um pedido por ligação. Chega para a API do motor e não traz
// dependências além do Qt Network.
// Recusa pedidos de páginas web que não sejam desta máquina (403) e corpos que não sejam JSON (415).
class HttpServer {
 public:
  using Handler = std::function<HttpReply(const HttpRequest&)>;

  HttpServer();

  bool listen(int port, QString* error);  // port 0: uma porta livre qualquer
  void close();
  int port() const { return server_.serverPort(); }

  void route(const std::string& method, const std::string& path, Handler handler);
  void setFallback(Handler handler);  // para os caminhos sem rota (por omissão: 404 ou 405)

 private:
  HttpReply dispatch(const HttpRequest& request) const;

  QTcpServer server_;
  std::map<std::pair<std::string, std::string>, Handler> routes_;
  Handler fallback_;
};

// {"error":"…"} com o código dado.
HttpReply httpError(int status, const std::string& message);

}  // namespace smartcg
