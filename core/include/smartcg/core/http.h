#pragma once

// O mínimo de HTTP/1.1 de que a API do motor precisa: ler um pedido e escrever o cabeçalho da resposta.
// Cada ligação serve um pedido e fecha.

#include <cstddef>
#include <map>
#include <string>
#include <string_view>

namespace smartcg {

inline constexpr std::size_t kMaxHttpHeader = 16 * 1024, kMaxHttpBody = 1024 * 1024;

struct HttpRequest {
  std::string method, path, query, body;
  std::map<std::string, std::string> headers;  // nomes em minúsculas
};

enum class HttpParse { Incomplete, Complete, Bad, TooLarge };

// Lê um pedido do princípio de `buffer`. Incomplete: faltam bytes; Bad: não é um pedido que se aceite.
HttpParse parseHttpRequest(std::string_view buffer, HttpRequest& request);

// O valor de `key` em "a=1&b=2"; vazio se não existir.
std::string httpQueryValue(std::string_view query, std::string_view key);

// Os programas não mandam o cabeçalho Origin; os navegadores mandam-no nos pedidos entre sítios.
// false quando o pedido vem de uma página web que não é desta máquina.
bool httpOriginIsLocal(const HttpRequest& request);

// A linha de estado e os cabeçalhos de uma resposta, até à linha em branco.
std::string httpResponseHead(int status, std::string_view contentType, std::size_t contentLength);

}  // namespace smartcg
