#include <smartcg/core/http.h>

#include <algorithm>
#include <cctype>

namespace smartcg {
namespace {

std::string_view trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
  return text;
}

std::string lower(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

const char* statusText(int status) {
  switch (status) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    case 415: return "Unsupported Media Type";
    case 422: return "Unprocessable Entity";
    case 500: return "Internal Server Error";
    case 503: return "Service Unavailable";
    default: return "Status";
  }
}

}  // namespace

HttpParse parseHttpRequest(std::string_view buffer, HttpRequest& request) {
  const std::size_t headEnd = buffer.find("\r\n\r\n");
  if (headEnd == std::string_view::npos) return buffer.size() > kMaxHttpHeader ? HttpParse::TooLarge : HttpParse::Incomplete;
  if (headEnd > kMaxHttpHeader) return HttpParse::TooLarge;
  std::string_view head = buffer.substr(0, headEnd);

  // Linha do pedido: MÉTODO SP alvo SP HTTP/1.x
  const std::size_t lineEnd = head.find("\r\n");
  const std::string_view line = head.substr(0, lineEnd);
  const std::size_t firstSpace = line.find(' '), lastSpace = line.rfind(' ');
  if (firstSpace == std::string_view::npos || lastSpace == firstSpace) return HttpParse::Bad;
  const std::string_view method = line.substr(0, firstSpace), target = line.substr(firstSpace + 1, lastSpace - firstSpace - 1),
                         version = line.substr(lastSpace + 1);
  if (method.empty() || !std::all_of(method.begin(), method.end(), [](char c) { return c >= 'A' && c <= 'Z'; })) return HttpParse::Bad;
  if (target.empty() || target.front() != '/' || target.find(' ') != std::string_view::npos) return HttpParse::Bad;
  if (!version.starts_with("HTTP/1.")) return HttpParse::Bad;

  HttpRequest parsed;
  parsed.method = std::string(method);
  const std::size_t question = target.find('?');
  parsed.path = std::string(target.substr(0, question));
  if (question != std::string_view::npos) parsed.query = std::string(target.substr(question + 1));

  std::string_view rest = lineEnd == std::string_view::npos ? std::string_view() : head.substr(lineEnd + 2);
  while (!rest.empty()) {
    const std::size_t end = rest.find("\r\n");
    const std::string_view header = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 2);
    const std::size_t colon = header.find(':');
    if (colon == std::string_view::npos || colon == 0) return HttpParse::Bad;
    parsed.headers[lower(trim(header.substr(0, colon)))] = std::string(trim(header.substr(colon + 1)));
  }

  if (parsed.headers.count("transfer-encoding")) return HttpParse::Bad;  // corpos aos bocados não são aceites
  std::size_t length = 0;
  if (const auto it = parsed.headers.find("content-length"); it != parsed.headers.end()) {
    const std::string& digits = it->second;
    if (digits.empty() || digits.size() > 9 || !std::all_of(digits.begin(), digits.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
      return HttpParse::Bad;
    length = static_cast<std::size_t>(std::stoul(digits));
    if (length > kMaxHttpBody) return HttpParse::TooLarge;
  }
  const std::size_t bodyStart = headEnd + 4;
  if (buffer.size() < bodyStart + length) return HttpParse::Incomplete;
  parsed.body = std::string(buffer.substr(bodyStart, length));
  request = std::move(parsed);
  return HttpParse::Complete;
}

std::string httpQueryValue(std::string_view query, std::string_view key) {
  while (!query.empty()) {
    const std::size_t amp = query.find('&');
    const std::string_view pair = query.substr(0, amp);
    query = amp == std::string_view::npos ? std::string_view() : query.substr(amp + 1);
    const std::size_t equals = pair.find('=');
    if (pair.substr(0, equals) == key) return equals == std::string_view::npos ? std::string() : std::string(pair.substr(equals + 1));
  }
  return {};
}

bool httpOriginIsLocal(const HttpRequest& request) {
  const auto it = request.headers.find("origin");
  if (it == request.headers.end()) return true;
  std::string_view origin = it->second;
  const std::size_t scheme = origin.find("://");
  if (scheme == std::string_view::npos) return false;  // "null" e afins
  std::string_view host = origin.substr(scheme + 3);
  if (host.starts_with("[::1]")) return host.size() == 5 || host[5] == ':';
  host = host.substr(0, host.find(':'));
  return host == "127.0.0.1" || host == "localhost";
}

std::string httpResponseHead(int status, std::string_view contentType, std::size_t contentLength) {
  std::string head = "HTTP/1.1 " + std::to_string(status) + " " + statusText(status) + "\r\n";
  head += "Content-Type: " + std::string(contentType) + "\r\n";
  head += "Content-Length: " + std::to_string(contentLength) + "\r\n";
  head += "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n";
  return head;
}

}  // namespace smartcg
