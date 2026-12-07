#include <smartcg/core/osc.h>

#include <charconv>
#include <cstring>
#include <string_view>

namespace smartcg {
namespace {

using Span = std::span<const std::uint8_t>;

std::size_t padded(std::size_t n) { return (n + 3) & ~static_cast<std::size_t>(3); }

std::int32_t readInt(Span s, std::size_t at) {
  const std::uint32_t v = (std::uint32_t{s[at]} << 24) | (std::uint32_t{s[at + 1]} << 16) | (std::uint32_t{s[at + 2]} << 8) | s[at + 3];
  return static_cast<std::int32_t>(v);
}

// Um texto terminado em zero e enchido até múltiplos de 4. Avança `pos` para além do enchimento.
bool readString(Span s, std::size_t& pos, std::string& out) {
  std::size_t end = pos;
  while (end < s.size() && s[end] != 0) ++end;
  if (end >= s.size()) return false;  // sem terminador
  const std::size_t length = end - pos;
  if (length > kMaxOscString) return false;
  const std::size_t next = pos + padded(length + 1);
  if (next > s.size()) return false;  // o enchimento está cortado
  out.assign(reinterpret_cast<const char*>(s.data()) + pos, length);
  pos = next;
  return true;
}

bool skip(Span s, std::size_t& pos, std::size_t bytes) {
  if (bytes > s.size() - pos) return false;
  pos += bytes;
  return true;
}

bool parseMessage(Span s, OscMessage& out) {
  std::size_t pos = 0;
  if (!readString(s, pos, out.address) || out.address.empty() || out.address[0] != '/') return false;
  if (pos == s.size()) return true;  // OSC antigo: sem etiquetas de tipo, sem argumentos
  std::string tags;
  if (!readString(s, pos, tags) || tags.empty() || tags[0] != ',') return false;
  if (tags.size() - 1 > kMaxOscArgs) return false;
  for (std::size_t i = 1; i < tags.size(); ++i) {
    OscArg arg;
    switch (tags[i]) {
      case 'i':
        if (s.size() - pos < 4) return false;
        arg.type = OscArg::Type::Int;
        arg.intValue = readInt(s, pos);
        pos += 4;
        break;
      case 'f': {
        if (s.size() - pos < 4) return false;
        const std::uint32_t bits = static_cast<std::uint32_t>(readInt(s, pos));
        std::memcpy(&arg.floatValue, &bits, 4);
        arg.type = OscArg::Type::Float;
        pos += 4;
        break;
      }
      case 's':
      case 'S':
        arg.type = OscArg::Type::String;
        if (!readString(s, pos, arg.text)) return false;
        break;
      case 'T': arg.type = OscArg::Type::True; break;
      case 'F': arg.type = OscArg::Type::False; break;
      case 'N': arg.type = OscArg::Type::Nil; break;
      case 'I': arg.type = OscArg::Type::Other; break;  // infinito: sem dados
      case 'h': case 't': case 'd':
        arg.type = OscArg::Type::Other;
        if (!skip(s, pos, 8)) return false;
        break;
      case 'c': case 'r': case 'm':
        arg.type = OscArg::Type::Other;
        if (!skip(s, pos, 4)) return false;
        break;
      case 'b': {
        if (s.size() - pos < 4) return false;
        const std::int32_t size = readInt(s, pos);
        pos += 4;
        if (size < 0 || !skip(s, pos, padded(static_cast<std::size_t>(size)))) return false;
        arg.type = OscArg::Type::Other;
        break;
      }
      default: return false;  // não se sabe quantos bytes ocupa
    }
    out.args.push_back(std::move(arg));
  }
  return true;
}

bool isBundle(Span s) { return s.size() >= 8 && std::memcmp(s.data(), "#bundle\0", 8) == 0; }

void parseElement(Span s, int depth, OscPacket& out) {
  if (isBundle(s)) {
    if (depth >= kMaxOscDepth || s.size() < 16) { ++out.rejected; return; }
    std::size_t pos = 16;  // "#bundle\0" e o instante
    while (pos < s.size()) {
      if (s.size() - pos < 4) { ++out.rejected; return; }
      const std::int32_t size = readInt(s, pos);
      pos += 4;
      if (size < 0 || static_cast<std::size_t>(size) > s.size() - pos) { ++out.rejected; return; }
      parseElement(s.subspan(pos, static_cast<std::size_t>(size)), depth + 1, out);
      pos += static_cast<std::size_t>(size);
    }
    return;
  }
  OscMessage message;
  if (!parseMessage(s, message)) { ++out.rejected; return; }
  if (out.messages.size() >= kMaxOscMessages) { ++out.rejected; return; }
  out.messages.push_back(std::move(message));
}

}  // namespace

OscPacket parseOsc(Span packet) {
  OscPacket out;
  if (packet.empty()) return out;
  if (packet.size() > kMaxOscPacket) { out.rejected = 1; return out; }
  parseElement(packet, 0, out);
  return out;
}

std::string oscArgText(const OscArg& arg) {
  switch (arg.type) {
    case OscArg::Type::Int: return std::to_string(arg.intValue);
    case OscArg::Type::Float: {
      char buffer[48];
      const auto result = std::to_chars(buffer, buffer + sizeof buffer, arg.floatValue);
      return std::string(buffer, result.ptr);
    }
    case OscArg::Type::String: return arg.text;
    case OscArg::Type::True: return "true";
    case OscArg::Type::False: return "false";
    default: return {};
  }
}

}  // namespace smartcg
