#include <smartcg/core/links.h>

#include <nlohmann/json.hpp>
#include <smartcg/core/rosstalk.h>
#include <smartcg/core/rundown.h>

#include <charconv>

namespace smartcg {
namespace {

using Json = nlohmann::json;

bool validIpv4(const std::string& text) {
  int parts = 0;
  std::size_t start = 0;
  while (start <= text.size()) {
    std::size_t end = text.find('.', start);
    if (end == std::string::npos) end = text.size();
    const std::string piece = text.substr(start, end - start);
    if (piece.empty() || piece.size() > 3) return false;
    int value = 0;
    for (char c : piece) {
      if (c < '0' || c > '9') return false;
      value = value * 10 + (c - '0');
    }
    if (value > 255) return false;
    ++parts;
    start = end + 1;
  }
  return parts == 4;
}

ListenerConfig readListener(const Json& root, const char* name, ListenerConfig defaults, std::vector<std::string>& problems) {
  ListenerConfig out = defaults;
  const auto found = root.find(name);
  if (found == root.end()) return out;
  const auto say = [&](const std::string& why) {
    problems.push_back(std::string(name) + ": " + why + "; fica desligado");
    out.enabled = false;
    return out;
  };
  if (!found->is_object()) return say("tem de ser um objeto");
  const auto enabled = found->find("enabled");
  if (enabled == found->end() || !enabled->is_boolean() || !enabled->get<bool>()) return out;
  if (const auto port = found->find("port"); port != found->end()) {
    if (!port->is_number_integer() || port->get<long long>() < 1024 || port->get<long long>() > 65535)
      return say("\"port\" tem de ser um número de 1024 a 65535");
    out.port = port->get<int>();
  }
  if (const auto bind = found->find("bind"); bind != found->end()) {
    if (!bind->is_string() || !validIpv4(bind->get<std::string>())) return say("\"bind\" tem de ser um endereço IPv4, como 127.0.0.1 ou 0.0.0.0");
    out.bind = bind->get<std::string>();
  }
  out.enabled = true;
  return out;
}

// Uma ação, ou uma lista delas, em corpos JSON. Vazio com `why` preenchido se não servir.
std::vector<std::string> readActions(const Json& doItem, std::string& why) {
  std::vector<std::string> out;
  const auto one = [&](const Json& j) {
    if (!j.is_object() || !j.contains("command") || !j["command"].is_string()) {
      why = "cada ação é um objeto com \"command\"";
      return false;
    }
    out.push_back(j.dump(-1, ' ', false, Json::error_handler_t::replace));
    return true;
  };
  if (doItem.is_array()) {
    if (doItem.empty() || doItem.size() > kMaxActionsPerBinding) {
      why = "\"do\" tem de ter de 1 a " + std::to_string(kMaxActionsPerBinding) + " ações";
      return {};
    }
    for (const Json& j : doItem)
      if (!one(j)) return {};
  } else if (!one(doItem)) {
    return {};
  }
  return out;
}

bool readBinding(const Json& j, Binding& out, std::string& why) {
  if (!j.is_object()) { why = "não é um objeto"; return false; }
  const auto when = j.find("when");
  const auto doItem = j.find("do");
  if (when == j.end() || !when->is_object()) { why = "falta \"when\""; return false; }
  if (doItem == j.end()) { why = "falta \"do\""; return false; }
  if (when->size() != 1) { why = "\"when\" tem de ter só um de osc, rosstalk ou tally"; return false; }
  if (const auto osc = when->find("osc"); osc != when->end()) {
    if (!osc->is_string() || osc->get<std::string>().empty() || osc->get<std::string>()[0] != '/' || osc->get<std::string>().size() > kMaxOscString) {
      why = "o endereço OSC tem de começar por /";
      return false;
    }
    out.kind = Binding::Kind::Osc;
    out.match = osc->get<std::string>();
  } else if (const auto ross = when->find("rosstalk"); ross != when->end()) {
    const auto canonical = ross->is_string() ? parseRossTalkLine(ross->get<std::string>()) : std::nullopt;
    if (!canonical) { why = "o RossTalk tem de ser \"GPI n\" ou \"CC banco:página:botão\""; return false; }
    out.kind = Binding::Kind::RossTalk;
    out.match = *canonical;
  } else if (const auto tally = when->find("tally"); tally != when->end()) {
    if (!tally->is_object()) { why = "\"tally\" tem de ser um objeto"; return false; }
    const auto source = tally->find("source");
    if (source == tally->end() || !source->is_number_integer() || source->get<long long>() < 0 || source->get<long long>() > 126) {
      why = "o tally precisa de \"source\" de 0 a 126";
      return false;
    }
    int lamp = 1;
    if (const auto l = tally->find("lamp"); l != tally->end()) {
      if (!l->is_number_integer() || l->get<long long>() < 1 || l->get<long long>() > 4) { why = "\"lamp\" é de 1 a 4"; return false; }
      lamp = l->get<int>();
    }
    const auto state = tally->find("state");
    if (state == tally->end() || !state->is_string() || (state->get<std::string>() != "on" && state->get<std::string>() != "off")) {
      why = "\"state\" é \"on\" ou \"off\"";
      return false;
    }
    out.kind = Binding::Kind::Tally;
    out.source = source->get<int>();
    out.lamp = lamp;
    out.on = state->get<std::string>() == "on";
  } else {
    why = "\"when\" tem de ser osc, rosstalk ou tally";
    return false;
  }
  out.actions = readActions(*doItem, why);
  return !out.actions.empty();
}

std::string compact(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }

// Um botão carregado (ou uma mensagem sem argumentos) dispara; soltar o botão (0, falso, nulo) não.
bool pressed(const OscMessage& m) {
  if (m.args.empty()) return true;
  const OscArg& a = m.args[0];
  switch (a.type) {
    case OscArg::Type::Int: return a.intValue != 0;
    case OscArg::Type::Float: return a.floatValue != 0.0f;
    case OscArg::Type::False:
    case OscArg::Type::Nil: return false;
    default: return true;
  }
}

std::vector<std::string_view> splitPath(std::string_view address) {
  std::vector<std::string_view> parts;
  std::size_t start = 1;  // salta a primeira barra
  while (start <= address.size()) {
    std::size_t end = address.find('/', start);
    if (end == std::string_view::npos) end = address.size();
    parts.push_back(address.substr(start, end - start));
    start = end + 1;
  }
  return parts;
}

bool validFieldId(std::string_view id) {
  if (id.empty() || id.size() > 48) return false;
  for (char c : id)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-')) return false;
  return true;
}

// O que /smartcg/… quer dizer. Vazio se não for um endereço embutido.
std::vector<std::string> builtinOsc(const OscMessage& m) {
  const auto parts = splitPath(m.address);
  if (parts.size() < 2 || parts[0] != "smartcg") return {};
  const std::string_view verb = parts[1];

  if (parts.size() == 2) {
    if (!pressed(m)) return {};
    if (verb == "next" || verb == "previous" || verb == "clear") return {compact({{"command", std::string(verb)}})};
    if (verb == "take" || verb == "out") {
      if (!m.args.empty() && m.args[0].type == OscArg::Type::String) {  // /smartcg/take "i4"
        if (!validId(m.args[0].text)) return {};
        return {compact({{"command", std::string(verb)}, {"item", m.args[0].text}})};
      }
      return {compact({{"command", std::string(verb)}})};
    }
    if (verb == "key" && !m.args.empty()) {  // /smartcg/key 3
      const OscArg& a = m.args[0];
      const int n = a.type == OscArg::Type::Int ? a.intValue : a.type == OscArg::Type::Float ? static_cast<int>(a.floatValue) : 0;
      if (n >= 1 && n <= 12) return {compact({{"command", "key"}, {"key", "F" + std::to_string(n)}})};
    }
    return {};
  }
  if (parts.size() == 3 && verb == "key") {  // /smartcg/key/F3
    const std::string key(parts[2]);
    if (!pressed(m) || key.empty() || !validKey(key)) return {};
    return {compact({{"command", "key"}, {"key", key}})};
  }
  if (verb == "item" && parts.size() >= 4) {
    const std::string id(parts[2]);
    if (!validId(id)) return {};
    if (parts.size() == 4) {
      const std::string_view action = parts[3];
      if (!pressed(m)) return {};
      if (action == "take" || action == "out" || action == "toggle" || action == "update")
        return {compact({{"command", std::string(action)}, {"item", id}})};
      return {};
    }
    if (parts.size() == 5 && parts[3] == "field" && validFieldId(parts[4]) && !m.args.empty()) {  // /smartcg/item/i4/field/f1 "texto"
      const std::string text = oscArgText(m.args[0]);
      if (m.args[0].type == OscArg::Type::Nil || m.args[0].type == OscArg::Type::Other) return {};
      return {compact({{"command", "edit"}, {"item", id}, {"fields", {{std::string(parts[4]), text}}}})};
    }
  }
  return {};
}

}  // namespace

LinksConfig parseLinks(std::string_view text) {
  const Json root = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded()) throw std::invalid_argument("o ficheiro das ligações não é JSON válido");
  if (!root.is_object()) throw std::invalid_argument("o ficheiro das ligações tem de ser um objeto JSON");
  LinksConfig config;
  config.osc = readListener(root, "osc", config.osc, config.problems);
  config.rosstalk = readListener(root, "rosstalk", config.rosstalk, config.problems);
  config.tally = readListener(root, "tally", config.tally, config.problems);

  const auto list = root.find("bindings");
  if (list == root.end()) return config;
  if (!list->is_array()) {
    config.problems.push_back("bindings: tem de ser uma lista");
    return config;
  }
  std::size_t number = 0;
  for (const Json& j : *list) {
    ++number;
    if (config.bindings.size() >= kMaxBindings) {
      config.problems.push_back("só se leem as primeiras " + std::to_string(kMaxBindings) + " ligações");
      break;
    }
    Binding binding;
    std::string why;
    if (readBinding(j, binding, why)) config.bindings.push_back(std::move(binding));
    else config.problems.push_back("ligação " + std::to_string(number) + ": " + why);
  }
  return config;
}

std::vector<std::string> actionsForOsc(const LinksConfig& config, const OscMessage& message) {
  std::vector<std::string> out;
  if (pressed(message))
    for (const Binding& b : config.bindings)
      if (b.kind == Binding::Kind::Osc && b.match == message.address) out.insert(out.end(), b.actions.begin(), b.actions.end());
  for (std::string& action : builtinOsc(message)) out.push_back(std::move(action));
  return out;
}

std::vector<std::string> actionsForRossTalk(const LinksConfig& config, const std::string& canonical) {
  std::vector<std::string> out;
  for (const Binding& b : config.bindings)
    if (b.kind == Binding::Kind::RossTalk && b.match == canonical) out.insert(out.end(), b.actions.begin(), b.actions.end());
  return out;
}

std::vector<std::string> actionsForTally(const LinksConfig& config, const TallyEvent& event) {
  std::vector<std::string> out;
  for (const Binding& b : config.bindings)
    if (b.kind == Binding::Kind::Tally && b.source == event.source && b.lamp == event.lamp && b.on == event.on)
      out.insert(out.end(), b.actions.begin(), b.actions.end());
  return out;
}

}  // namespace smartcg
