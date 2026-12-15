#include <smartcg/core/mos.h>

#include <nlohmann/json.hpp>
#include <smartcg/core/xml.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <stdexcept>

namespace smartcg {
namespace {

using Json = nlohmann::json;

constexpr std::size_t kMaxPending = 4 * 1024 * 1024;

std::optional<int> toInt(const std::string& text) {
  int value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc() || end != text.data() + text.size()) return std::nullopt;
  return value;
}

std::optional<double> toDouble(const std::string& text) {
  if (text.empty()) return std::nullopt;
  try {
    std::size_t used = 0;
    const double value = std::stod(text, &used);
    if (used != text.size()) return std::nullopt;
    return value;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

// O que o payload diz de um campo: <field id="f0">texto</field>, <f0>texto</f0> ou, dentro de <fields>, as duas formas.
void readFieldNode(const XmlNode& node, FieldValues& fields) {
  if (node.name == "field") {
    std::string id = node.attribute("id");
    if (id.empty()) id = node.attribute("name");
    if (!id.empty()) fields[id] = node.text;
    return;
  }
  if (node.children.empty()) fields[node.name] = node.text;
}

MosItem parseItem(const XmlNode& node) {
  MosItem item;
  item.itemID = node.childText("itemID");
  item.objID = node.childText("objID");
  item.slug = node.childText("itemSlug");
  const XmlNode* payload = node.find("mosPayload");
  if (!payload) return item;
  for (const XmlNode& child : payload->children) {
    if (child.name == "scene") item.scene = child.trimmed();
    else if (child.name == "layer") item.layer = toInt(child.trimmed());
    else if (child.name == "duration") item.duration = toDouble(child.trimmed());
    else if (child.name == "name") item.name = child.text;
    else if (child.name == "key") item.key = child.trimmed();
    else if (child.name == "fields") {
      for (const XmlNode& field : child.children) readFieldNode(field, item.fields);
    } else {
      readFieldNode(child, item.fields);
    }
  }
  return item;
}

MosStory parseStory(const XmlNode& node) {
  MosStory story;
  story.storyID = node.childText("storyID");
  story.slug = node.childText("storySlug");
  for (const XmlNode* item : node.childrenNamed("item")) story.items.push_back(parseItem(*item));
  return story;
}

std::vector<std::string> textsOf(const XmlNode& parent, std::string_view name) {
  std::vector<std::string> out;
  for (const XmlNode* node : parent.childrenNamed(name)) out.push_back(node->trimmed());
  return out;
}

void readStories(const XmlNode& body, MosMessage& message) {
  for (const XmlNode* story : body.childrenNamed("story")) message.stories.push_back(parseStory(*story));
}

// roElementAction: o mesmo que as mensagens de histórias e de itens, escrito de outra maneira.
void readElementAction(const XmlNode& body, MosMessage& message) {
  const std::string operation = body.attribute("operation");
  const XmlNode* target = body.child("element_target");
  const XmlNode* source = body.child("element_source");
  const std::string targetStory = target ? target->childText("storyID") : std::string();
  const std::string targetItem = target ? target->childText("itemID") : std::string();
  const bool itemLevel = !targetItem.empty();
  message.kind = MosKind::Unsupported;
  if (itemLevel) {
    message.storyID = targetStory;
    message.itemIDs = {targetItem};
    if (source)
      for (const XmlNode* item : source->childrenNamed("item")) message.items.push_back(parseItem(*item));
    if (operation == "INSERT") message.kind = MosKind::RoItemInsert;
    else if (operation == "REPLACE") message.kind = MosKind::RoItemReplace;
    else if (operation == "DELETE") message.kind = MosKind::RoItemDelete;
    return;
  }
  message.storyIDs = {targetStory};
  if (source) readStories(*source, message);
  if (operation == "INSERT") message.kind = targetStory.empty() ? MosKind::RoStoryAppend : MosKind::RoStoryInsert;
  else if (operation == "REPLACE") message.kind = MosKind::RoStoryReplace;
  else if (operation == "DELETE") message.kind = MosKind::RoStoryDelete;
  else if ((operation == "MOVE" || operation == "SWAP") && source) {
    const std::vector<std::string> moved = textsOf(*source, "storyID");
    if (moved.empty()) return;
    if (operation == "MOVE") message.storyIDs = {moved.front(), targetStory};
    else message.storyIDs = {targetStory, moved.front()};
    message.kind = operation == "MOVE" ? MosKind::RoStoryMove : MosKind::RoStorySwap;
  }
}

std::string wrap(const MosMessage& request, std::string_view ownID, const std::string& body) {
  std::string out = "<mos><mosID>" + xmlEscape(ownID) + "</mosID><ncsID>" + xmlEscape(request.ncsID) + "</ncsID>";
  if (!request.messageID.empty()) out += "<messageID>" + xmlEscape(request.messageID) + "</messageID>";
  return out + body + "</mos>";
}

void putUtf16(std::string& out, std::uint32_t cp, bool bigEndian) {
  const auto unit = [&](std::uint16_t value) {
    const char high = static_cast<char>(value >> 8), low = static_cast<char>(value & 0xFF);
    if (bigEndian) { out += high; out += low; }
    else { out += low; out += high; }
  };
  if (cp >= 0x10000) {
    cp -= 0x10000;
    unit(static_cast<std::uint16_t>(0xD800 + (cp >> 10)));
    unit(static_cast<std::uint16_t>(0xDC00 + (cp & 0x3FF)));
  } else {
    unit(static_cast<std::uint16_t>(cp));
  }
}

void putUtf8(std::string& out, std::uint32_t cp) {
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

// Descodifica o que der de `bytes` e devolve quantos bytes gastou (um par de substitutos partido espera pelo resto).
std::size_t decodeUtf16(std::string_view bytes, bool bigEndian, std::string& out) {
  const auto unitAt = [&](std::size_t i) -> std::uint32_t {
    const auto a = static_cast<std::uint8_t>(bytes[i]), b = static_cast<std::uint8_t>(bytes[i + 1]);
    return bigEndian ? (static_cast<std::uint32_t>(a) << 8 | b) : (static_cast<std::uint32_t>(b) << 8 | a);
  };
  std::size_t i = 0;
  while (i + 1 < bytes.size()) {
    const std::uint32_t unit = unitAt(i);
    if (unit >= 0xD800 && unit <= 0xDBFF) {
      if (i + 3 >= bytes.size()) break;  // falta o segundo substituto
      const std::uint32_t low = unitAt(i + 2);
      if (low >= 0xDC00 && low <= 0xDFFF) {
        putUtf8(out, 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00));
        i += 4;
      } else {
        putUtf8(out, 0xFFFD);
        i += 2;
      }
    } else if (unit >= 0xDC00 && unit <= 0xDFFF) {
      putUtf8(out, 0xFFFD);
      i += 2;
    } else {
      putUtf8(out, unit);
      i += 2;
    }
  }
  return i;
}

}  // namespace

MosConfig parseMosConfig(std::string_view text) {
  const Json root = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (!root.is_object()) throw std::invalid_argument("mos.json tem de ser um objeto JSON");
  MosConfig config;
  const auto port = [&](const char* key, int& target) {
    const auto it = root.find(key);
    if (it == root.end()) return;
    if (it->is_number_integer() && it->get<int>() >= 1 && it->get<int>() <= 65535) target = it->get<int>();
    else config.problems.push_back(std::string("\"") + key + "\" tem de ser uma porta de 1 a 65535; fica " + std::to_string(target));
  };
  const auto str = [&](const char* key, std::string& target) {
    const auto it = root.find(key);
    if (it == root.end()) return;
    if (it->is_string() && !it->get<std::string>().empty()) target = it->get<std::string>();
    else config.problems.push_back(std::string("\"") + key + "\" tem de ser texto; fica \"" + target + "\"");
  };
  if (const auto it = root.find("enabled"); it != root.end()) {
    if (it->is_boolean()) config.enabled = it->get<bool>();
    else config.problems.push_back("\"enabled\" tem de ser verdadeiro ou falso; fica desligado");
  }
  str("mosID", config.mosID);
  str("bind", config.bind);
  str("project", config.project);
  port("upperPort", config.upperPort);
  port("lowerPort", config.lowerPort);
  if (const auto it = root.find("ncsIDs"); it != root.end()) {
    if (it->is_array()) {
      for (const Json& id : *it)
        if (id.is_string() && !id.get<std::string>().empty()) config.ncsIDs.push_back(id.get<std::string>());
        else config.problems.push_back("\"ncsIDs\" só leva textos; saltei um valor");
    } else {
      config.problems.push_back("\"ncsIDs\" tem de ser uma lista de textos; aceita-se qualquer NCS");
    }
  }
  if (config.upperPort == config.lowerPort) {
    config.problems.push_back("as duas portas são iguais; ficam 10541 e 10540");
    config.upperPort = 10541;
    config.lowerPort = 10540;
  }
  return config;
}

MosMessage parseMosMessage(std::string_view xml) {
  const XmlNode root = parseXml(xml);
  if (root.name != "mos") throw std::invalid_argument("não é uma mensagem MOS: a raiz é <" + root.name + ">");
  MosMessage message;
  message.mosID = root.childText("mosID");
  message.ncsID = root.childText("ncsID");
  message.messageID = root.childText("messageID");
  const XmlNode* body = nullptr;
  for (const XmlNode& child : root.children)
    if (child.name != "mosID" && child.name != "ncsID" && child.name != "messageID") {
      body = &child;
      break;
    }
  if (!body) throw std::invalid_argument("a mensagem MOS não traz nada");
  message.name = body->name;
  message.roID = body->childText("roID");
  message.roSlug = body->childText("roSlug");
  const std::string& n = body->name;
  if (n == "heartbeat") message.kind = MosKind::Heartbeat;
  else if (n == "reqMachInfo") message.kind = MosKind::ReqMachInfo;
  else if (n == "roCreate" || n == "roReplace") {
    message.kind = n == "roCreate" ? MosKind::RoCreate : MosKind::RoReplace;
    readStories(*body, message);
  } else if (n == "roDelete") message.kind = MosKind::RoDelete;
  else if (n == "roStoryAppend") {
    message.kind = MosKind::RoStoryAppend;
    readStories(*body, message);
  } else if (n == "roStoryInsert" || n == "roStoryReplace") {
    message.kind = n == "roStoryInsert" ? MosKind::RoStoryInsert : MosKind::RoStoryReplace;
    message.storyIDs = textsOf(*body, "storyID");
    readStories(*body, message);
  } else if (n == "roStoryDelete") {
    message.kind = MosKind::RoStoryDelete;
    message.storyIDs = textsOf(*body, "storyID");
  } else if (n == "roStoryMove" || n == "roStorySwap") {
    message.kind = n == "roStoryMove" ? MosKind::RoStoryMove : MosKind::RoStorySwap;
    message.storyIDs = textsOf(*body, "storyID");
  } else if (n == "roItemInsert" || n == "roItemReplace") {
    message.kind = n == "roItemInsert" ? MosKind::RoItemInsert : MosKind::RoItemReplace;
    message.storyID = body->childText("storyID");
    message.itemIDs = textsOf(*body, "itemID");
    for (const XmlNode* item : body->childrenNamed("item")) message.items.push_back(parseItem(*item));
  } else if (n == "roItemDelete") {
    message.kind = MosKind::RoItemDelete;
    message.storyID = body->childText("storyID");
    message.itemIDs = textsOf(*body, "itemID");
  } else if (n == "roElementAction") {
    readElementAction(*body, message);
  } else if (n == "roMetadataReplace" || n == "roReadyToAir" || n == "roStat" || n == "roStoryStatus" || n == "roItemStat" || n == "roElementStat") {
    message.kind = MosKind::Ignored;
  } else if (n.rfind("ro", 0) == 0 && n.size() > 2 && std::isupper(static_cast<unsigned char>(n[2])) && n != "roAck") {
    message.kind = MosKind::Unsupported;
  } else {
    message.kind = MosKind::Other;
  }
  return message;
}

std::string mosHeartbeatReply(const MosMessage& request, std::string_view ownID, std::string_view isoTime) {
  return wrap(request, ownID, "<heartbeat><time>" + xmlEscape(isoTime) + "</time></heartbeat>");
}

std::string mosMachInfoReply(const MosMessage& request, std::string_view ownID, std::string_view version, std::string_view isoTime) {
  std::string body = "<listMachInfo><manufacturer>Smart CG Pro</manufacturer><model>smartcg-engine</model><hwRev></hwRev><swRev>" +
                     xmlEscape(version) + "</swRev><DOM></DOM><SN></SN><ID>" + xmlEscape(ownID) + "</ID><time>" + xmlEscape(isoTime) +
                     "</time><opTime></opTime><mosRev>2.8.5</mosRev><supportedProfiles deviceType=\"MOS\">";
  for (int profile = 0; profile <= 7; profile++)
    body += "<mosProfile number=\"" + std::to_string(profile) + "\">" + (profile == 0 || profile == 2 ? "YES" : "NO") + "</mosProfile>";
  body += "</supportedProfiles></listMachInfo>";
  return wrap(request, ownID, body);
}

std::string mosAckReply(const MosMessage& request, std::string_view ownID, std::string_view status) {
  return wrap(request, ownID, "<roAck><roID>" + xmlEscape(request.roID) + "</roID><roStatus>" + xmlEscape(status) + "</roStatus></roAck>");
}

std::string mosToUtf8(std::string_view bytes, MosEncoding encoding) {
  if (encoding == MosEncoding::Utf8) {
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.remove_prefix(3);
    return std::string(bytes);
  }
  const bool big = encoding == MosEncoding::Utf16BE;
  if (bytes.size() >= 2) {
    const auto a = static_cast<std::uint8_t>(bytes[0]), b = static_cast<std::uint8_t>(bytes[1]);
    if ((big && a == 0xFE && b == 0xFF) || (!big && a == 0xFF && b == 0xFE)) bytes.remove_prefix(2);
  }
  std::string out;
  decodeUtf16(bytes, big, out);
  return out;
}

std::string mosFromUtf8(std::string_view utf8, MosEncoding encoding) {
  if (encoding == MosEncoding::Utf8) return std::string(utf8);
  const bool big = encoding == MosEncoding::Utf16BE;
  std::string out;
  out.reserve(utf8.size() * 2);
  for (std::size_t i = 0; i < utf8.size();) {
    const auto c = static_cast<std::uint8_t>(utf8[i]);
    std::uint32_t cp = 0xFFFD;
    std::size_t length = 1;
    if (c < 0x80) cp = c;
    else if ((c >> 5) == 0x6) { length = 2; cp = c & 0x1F; }
    else if ((c >> 4) == 0xE) { length = 3; cp = c & 0x0F; }
    else if ((c >> 3) == 0x1E) { length = 4; cp = c & 0x07; }
    if (length > 1) {
      if (i + length > utf8.size()) { cp = 0xFFFD; length = utf8.size() - i; }
      else
        for (std::size_t k = 1; k < length; k++) cp = (cp << 6) | (static_cast<std::uint8_t>(utf8[i + k]) & 0x3F);
    }
    putUtf16(out, cp, big);
    i += length;
  }
  return out;
}

std::vector<std::string> MosStreamReader::feed(std::string_view bytes) {
  std::vector<std::string> messages;
  if (overflowed_) return messages;
  raw_.append(bytes);
  if (!known_) {
    if (raw_.size() < 2) return messages;
    const auto a = static_cast<std::uint8_t>(raw_[0]), b = static_cast<std::uint8_t>(raw_[1]);
    if (a == 0xFE && b == 0xFF) { encoding_ = MosEncoding::Utf16BE; raw_.erase(0, 2); }
    else if (a == 0xFF && b == 0xFE) { encoding_ = MosEncoding::Utf16LE; raw_.erase(0, 2); }
    else if (a == 0xEF && b == 0xBB) {
      if (raw_.size() < 3) return messages;
      encoding_ = MosEncoding::Utf8;
      raw_.erase(0, 3);
    } else if (a == 0x00 && b != 0x00) encoding_ = MosEncoding::Utf16BE;
    else if (b == 0x00 && a != 0x00) encoding_ = MosEncoding::Utf16LE;
    else encoding_ = MosEncoding::Utf8;
    known_ = true;
  }
  if (encoding_ == MosEncoding::Utf8) {
    text_ += raw_;
    raw_.clear();
  } else {
    const std::size_t used = decodeUtf16(raw_, encoding_ == MosEncoding::Utf16BE, text_);
    raw_.erase(0, used);
  }
  static constexpr std::string_view kEnd = "</mos>";
  for (;;) {
    const std::size_t end = text_.find(kEnd);
    if (end == std::string::npos) break;
    const std::size_t start = text_.find("<mos");
    if (start != std::string::npos && start < end) messages.push_back(text_.substr(start, end + kEnd.size() - start));
    text_.erase(0, end + kEnd.size());
  }
  if (text_.size() > kMaxPending || raw_.size() > kMaxPending) {
    overflowed_ = true;
    text_.clear();
    raw_.clear();
  }
  return messages;
}

}  // namespace smartcg
