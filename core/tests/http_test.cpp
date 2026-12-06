#include <doctest/doctest.h>
#include <smartcg/core/http.h>

using namespace smartcg;

TEST_CASE("HTTP: pedido completo, com cabeçalhos, pesquisa e corpo") {
  HttpRequest r;
  CHECK(parseHttpRequest("POST /api/playout?x=1&width=480 HTTP/1.1\r\nHost: 127.0.0.1:5700\r\nContent-Type: application/json\r\nContent-Length: 7\r\n\r\n{\"a\"", r) == HttpParse::Incomplete);   // faltam 3 bytes do corpo
  REQUIRE(parseHttpRequest("POST /api/playout?x=1&width=480 HTTP/1.1\r\nHost: 127.0.0.1:5700\r\nContent-Type: application/json\r\nContent-Length: 7\r\n\r\n{\"a\":1}", r) == HttpParse::Complete);
  CHECK(r.method == "POST"); CHECK(r.path == "/api/playout"); CHECK(r.body == "{\"a\":1}");
  CHECK(r.headers.at("content-type") == "application/json"); CHECK(r.headers.at("host") == "127.0.0.1:5700");
  CHECK(httpQueryValue(r.query, "width") == "480"); CHECK(httpQueryValue(r.query, "x") == "1"); CHECK(httpQueryValue(r.query, "falta").empty());
  HttpRequest g; REQUIRE(parseHttpRequest("GET /api/state HTTP/1.1\r\n\r\n", g) == HttpParse::Complete); CHECK(g.body.empty()); CHECK(g.query.empty());
}

TEST_CASE("HTTP: pedidos a meio, estragados ou grandes demais") {
  HttpRequest r;
  CHECK(parseHttpRequest("", r) == HttpParse::Incomplete);
  CHECK(parseHttpRequest("GET /api/state HTTP/1.1\r\nHost: x\r\n", r) == HttpParse::Incomplete);
  CHECK(parseHttpRequest("isto nao e http\r\n\r\n", r) == HttpParse::Bad);
  CHECK(parseHttpRequest("GET api/state HTTP/1.1\r\n\r\n", r) == HttpParse::Bad);               // o caminho começa por /
  CHECK(parseHttpRequest("GET /a HTTP/1.1\r\nsem dois pontos\r\n\r\n", r) == HttpParse::Bad);
  CHECK(parseHttpRequest("POST /a HTTP/1.1\r\nContent-Length: dez\r\n\r\n", r) == HttpParse::Bad);
  CHECK(parseHttpRequest("POST /a HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n", r) == HttpParse::Bad);
  CHECK(parseHttpRequest("POST /a HTTP/1.1\r\nContent-Length: " + std::to_string(kMaxHttpBody + 1) + "\r\n\r\n", r) == HttpParse::TooLarge);
  CHECK(parseHttpRequest(std::string(kMaxHttpHeader + 10, 'a'), r) == HttpParse::TooLarge);  // cabeçalho sem fim
}

TEST_CASE("HTTP: só programas e páginas desta máquina; uma página web de fora é recusada") {
  auto with = [](const char* origin) { HttpRequest r; if (origin) r.headers["origin"] = origin; return r; };
  CHECK(httpOriginIsLocal(with(nullptr)));                         // programas (Studio, Companion) não mandam Origin
  CHECK(httpOriginIsLocal(with("http://127.0.0.1:8000"))); CHECK(httpOriginIsLocal(with("http://localhost")));
  CHECK_FALSE(httpOriginIsLocal(with("https://exemplo.pt"))); CHECK_FALSE(httpOriginIsLocal(with("null")));
  CHECK_FALSE(httpOriginIsLocal(with("http://127.0.0.1.exemplo.pt")));
}

TEST_CASE("HTTP: a resposta leva o tamanho, o tipo e fecha a ligação") {
  const std::string head = httpResponseHead(422, "application/json", 17);
  CHECK(head.starts_with("HTTP/1.1 422 ")); CHECK(head.ends_with("\r\n\r\n"));
  CHECK(head.find("Content-Length: 17\r\n") != std::string::npos); CHECK(head.find("Content-Type: application/json\r\n") != std::string::npos);
  CHECK(head.find("Connection: close\r\n") != std::string::npos);
  CHECK(httpResponseHead(200, "image/png", 0).starts_with("HTTP/1.1 200 OK\r\n"));
}
