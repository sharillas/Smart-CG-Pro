#include <smartcg/core/xml.h>

#include <cctype>
#include <cstdint>
#include <stdexcept>

namespace smartcg {
namespace {

[[noreturn]] void bad(const std::string& what) { throw std::invalid_argument("XML mal formado: " + what); }

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool isNameChar(char c) {
  const auto u = static_cast<unsigned char>(c);
  return std::isalnum(u) || c == '_' || c == '-' || c == '.' || c == ':' || u >= 0x80;
}

void appendUtf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) out += static_cast<char>(cp);
  else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

class Parser {
 public:
  explicit Parser(std::string_view text) : s_(text) {}

  XmlNode run() {
    if (s_.size() > kMaxXmlBytes) bad("a mensagem é grande demais");
    if (s_.starts_with("\xEF\xBB\xBF")) pos_ = 3;
    skipMisc();
    if (eof() || s_[pos_] != '<') bad("não há nenhum elemento");
    XmlNode root = element(0);
    skipMisc();
    if (!eof()) bad("há texto depois do elemento raiz");
    return root;
  }

 private:
  bool eof() const { return pos_ >= s_.size(); }
  bool looking(std::string_view what) const { return s_.substr(pos_, what.size()) == what; }
  void skipSpace() {
    while (!eof() && isSpace(s_[pos_])) pos_++;
  }

  // Espaços, a declaração <?xml ...?>, comentários e <!DOCTYPE ...> antes e depois do elemento raiz.
  void skipMisc() {
    for (;;) {
      skipSpace();
      if (looking("<?")) skipUntil("?>");
      else if (looking("<!--")) skipUntil("-->");
      else if (looking("<!DOCTYPE")) skipUntil(">");
      else return;
    }
  }

  void skipUntil(std::string_view end) {
    const std::size_t at = s_.find(end, pos_);
    if (at == std::string_view::npos) bad("falta \"" + std::string(end) + "\"");
    pos_ = at + end.size();
  }

  std::string name() {
    const std::size_t start = pos_;
    while (!eof() && isNameChar(s_[pos_])) pos_++;
    if (pos_ == start) bad("falta um nome");
    return std::string(s_.substr(start, pos_ - start));
  }

  // Troca as entidades (&amp; &lt; &gt; &quot; &apos; &#N; &#xH;) pelo que valem.
  std::string decode(std::string_view raw) const {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); i++) {
      if (raw[i] != '&') {
        out += raw[i];
        continue;
      }
      const std::size_t end = raw.find(';', i);
      if (end == std::string_view::npos || end - i > 12) {
        out += raw[i];  // um & solto: fica como está
        continue;
      }
      const std::string_view entity = raw.substr(i + 1, end - i - 1);
      if (entity == "amp") out += '&';
      else if (entity == "lt") out += '<';
      else if (entity == "gt") out += '>';
      else if (entity == "quot") out += '"';
      else if (entity == "apos") out += '\'';
      else if (entity.size() > 1 && entity[0] == '#') {
        std::uint32_t cp = 0;
        bool good = true;
        const bool hex = entity[1] == 'x' || entity[1] == 'X';
        for (std::size_t k = hex ? 2 : 1; k < entity.size(); k++) {
          const char c = entity[k];
          const int digit = std::isdigit(static_cast<unsigned char>(c)) ? c - '0' : hex && std::isxdigit(static_cast<unsigned char>(c)) ? (std::tolower(c) - 'a' + 10) : -1;
          if (digit < 0) { good = false; break; }
          cp = cp * (hex ? 16 : 10) + static_cast<std::uint32_t>(digit);
          if (cp > 0x10FFFF) { good = false; break; }
        }
        if (good && cp != 0) appendUtf8(out, cp);
        else out.append(raw.substr(i, end - i + 1));
      } else {
        out.append(raw.substr(i, end - i + 1));  // uma entidade que não conhecemos fica como veio
      }
      i = end;
    }
    return out;
  }

  XmlNode element(int depth) {
    if (depth >= kMaxXmlDepth) bad("elementos dentro de elementos a mais");
    if (++nodes_ > kMaxXmlNodes) bad("elementos a mais");
    pos_++;  // '<'
    XmlNode node;
    node.name = name();
    for (;;) {
      skipSpace();
      if (eof()) bad("o elemento <" + node.name + "> não fecha");
      if (looking("/>")) {
        pos_ += 2;
        return node;
      }
      if (s_[pos_] == '>') {
        pos_++;
        break;
      }
      std::string attribute = name();
      skipSpace();
      if (eof() || s_[pos_] != '=') bad("falta o = no atributo " + attribute);
      pos_++;
      skipSpace();
      if (eof() || (s_[pos_] != '"' && s_[pos_] != '\'')) bad("o valor do atributo " + attribute + " não tem aspas");
      const char quote = s_[pos_++];
      const std::size_t end = s_.find(quote, pos_);
      if (end == std::string_view::npos) bad("o atributo " + attribute + " não fecha");
      node.attributes.emplace_back(std::move(attribute), decode(s_.substr(pos_, end - pos_)));
      pos_ = end + 1;
    }
    // O conteúdo.
    for (;;) {
      if (eof()) bad("o elemento <" + node.name + "> não fecha");
      if (s_[pos_] != '<') {
        const std::size_t end = s_.find('<', pos_);
        if (end == std::string_view::npos) bad("o elemento <" + node.name + "> não fecha");
        node.text += decode(s_.substr(pos_, end - pos_));
        pos_ = end;
      } else if (looking("</")) {
        pos_ += 2;
        const std::string closing = name();
        skipSpace();
        if (eof() || s_[pos_] != '>') bad("o fecho de </" + closing + "> não acaba");
        pos_++;
        if (closing != node.name) bad("</" + closing + "> não fecha <" + node.name + ">");
        break;
      } else if (looking("<!--")) {
        skipUntil("-->");
      } else if (looking("<![CDATA[")) {
        const std::size_t start = pos_ + 9;
        const std::size_t end = s_.find("]]>", start);
        if (end == std::string_view::npos) bad("um CDATA não fecha");
        node.text.append(s_.substr(start, end - start));
        pos_ = end + 3;
      } else if (looking("<?")) {
        skipUntil("?>");
      } else {
        node.children.push_back(element(depth + 1));
      }
    }
    // O espaço entre os filhos não é texto.
    if (!node.children.empty()) {
      bool blank = true;
      for (const char c : node.text)
        if (!isSpace(c)) { blank = false; break; }
      if (blank) node.text.clear();
    }
    return node;
  }

  std::string_view s_;
  std::size_t pos_ = 0;
  std::size_t nodes_ = 0;
};

std::string trim(std::string_view text) {
  std::size_t a = 0, b = text.size();
  while (a < b && isSpace(text[a])) a++;
  while (b > a && isSpace(text[b - 1])) b--;
  return std::string(text.substr(a, b - a));
}

}  // namespace

const XmlNode* XmlNode::child(std::string_view childName) const {
  for (const XmlNode& node : children)
    if (node.name == childName) return &node;
  return nullptr;
}

std::string XmlNode::childText(std::string_view childName) const {
  const XmlNode* node = child(childName);
  return node ? node->trimmed() : std::string();
}

std::vector<const XmlNode*> XmlNode::childrenNamed(std::string_view childName) const {
  std::vector<const XmlNode*> found;
  for (const XmlNode& node : children)
    if (node.name == childName) found.push_back(&node);
  return found;
}

const XmlNode* XmlNode::find(std::string_view descendant) const {
  for (const XmlNode& node : children) {
    if (node.name == descendant) return &node;
    if (const XmlNode* deeper = node.find(descendant)) return deeper;
  }
  return nullptr;
}

std::string XmlNode::attribute(std::string_view attributeName) const {
  for (const auto& [key, value] : attributes)
    if (key == attributeName) return value;
  return {};
}

std::string XmlNode::trimmed() const { return trim(text); }

XmlNode parseXml(std::string_view text) { return Parser(text).run(); }

std::string xmlEscape(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (const char c : text) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
  return out;
}

}  // namespace smartcg
