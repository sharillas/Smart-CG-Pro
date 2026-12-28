#include <smartcg/core/scene_json.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace smartcg {
namespace {

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

[[noreturn]] void fail(const std::string& path, const std::string& what) { throw SceneError(path + ": " + what); }

std::string trimNumber(double v) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%g", v);
  return buffer;
}

const json* find(const json& object, const char* key) {
  const auto it = object.find(key);
  return it == object.end() ? nullptr : &*it;
}

double number(const json& object, const char* key, const std::string& prefix, double fallback, double min, double max) {
  const json* v = find(object, key);
  if (!v) return fallback;
  if (!v->is_number()) fail(prefix + key, "tem de ser um número");
  const double d = v->get<double>();
  if (!(d >= min && d <= max)) fail(prefix + key, "tem de estar entre " + trimNumber(min) + " e " + trimNumber(max));
  return d;
}

int integer(const json& object, const char* key, const std::string& prefix, int fallback, int min, int max) {
  const json* v = find(object, key);
  if (!v) return fallback;
  if (!v->is_number_integer()) fail(prefix + key, "tem de ser um número inteiro");
  const auto n = v->get<long long>();
  if (n < min || n > max) fail(prefix + key, "tem de estar entre " + std::to_string(min) + " e " + std::to_string(max));
  return static_cast<int>(n);
}

std::string text(const json& object, const char* key, const std::string& prefix, const std::string& fallback) {
  const json* v = find(object, key);
  if (!v) return fallback;
  if (!v->is_string()) fail(prefix + key, "tem de ser texto");
  return v->get<std::string>();
}

bool boolean(const json& object, const char* key, const std::string& prefix, bool fallback) {
  const json* v = find(object, key);
  if (!v) return fallback;
  if (!v->is_boolean()) fail(prefix + key, "tem de ser true ou false");
  return v->get<bool>();
}

Color color(const json& object, const char* key, const std::string& prefix, Color fallback) {
  const json* v = find(object, key);
  if (!v) return fallback;
  if (!v->is_string()) fail(prefix + key, "tem de ser uma cor \"#RRGGBB\"");
  try {
    return parseColor(v->get<std::string>());
  } catch (const SceneError& e) {
    fail(prefix + key, e.what());
  }
}

const json& arrayOf(const json& object, const char* key, const std::string& prefix) {
  static const json empty = json::array();
  const json* v = find(object, key);
  if (!v) return empty;
  if (!v->is_array()) fail(prefix + key, "tem de ser uma lista");
  return *v;
}

// Caminho de um ficheiro da cena (imagem, vídeo, áudio) relativo à pasta da cena, com "/" como separador.
// Vazio só se `required` for falso.
std::string sceneFile(const json& object, const char* key, const std::string& prefix, const char* what, bool required) {
  std::string file = text(object, key, prefix, "");
  std::replace(file.begin(), file.end(), '\\', '/');
  if (file.empty()) {
    if (required) fail(prefix + key, std::string("falta o ficheiro ") + what);
    return file;
  }
  if (file.front() == '/' || file.find(':') != std::string::npos) fail(prefix + key, "tem de ser relativo à pasta da cena");
  std::size_t start = 0;
  while (start <= file.size()) {
    const std::size_t end = std::min(file.find('/', start), file.size());
    if (file.compare(start, end - start, "..") == 0) fail(prefix + key, "não pode sair da pasta da cena");
    start = end + 1;
  }
  return file;
}

std::string imageFile(const json& object, const std::string& prefix) { return sceneFile(object, "file", prefix, "da imagem", true); }

Node parseNode(const json& j, const std::string& prefix, const std::set<std::string>& fieldIds) {
  if (!j.is_object()) fail(prefix.substr(0, prefix.size() - 1), "tem de ser um objeto");
  Node node;
  node.id = text(j, "id", prefix, "");
  if (node.id.empty() || node.id == "*") fail(prefix + "id", "falta o id do nó");

  const std::string kind = text(j, "kind", prefix, "");
  if (kind == "rect") node.kind = NodeKind::Rect;
  else if (kind == "image") node.kind = NodeKind::Image;
  else if (kind == "text") node.kind = NodeKind::Text;
  else if (kind == "ellipse") node.kind = NodeKind::Ellipse;
  else if (kind == "video") node.kind = NodeKind::Video;
  else fail(prefix + "kind", "tem de ser \"rect\", \"ellipse\", \"image\", \"video\" ou \"text\"");
  node.name = text(j, "name", prefix, "");
  node.visible = boolean(j, "visible", prefix, true);

  const double far = 1e6;
  node.x = number(j, "x", prefix, 0, -far, far);
  node.y = number(j, "y", prefix, 0, -far, far);
  node.width = number(j, "width", prefix, 0, 0, far);
  node.height = number(j, "height", prefix, 0, 0, far);
  node.opacity = number(j, "opacity", prefix, 1, 0, 1);
  node.fill = color(j, "fill", prefix, node.fill);
  node.radius = number(j, "radius", prefix, 0, 0, far);

  if (node.kind == NodeKind::Image) node.file = imageFile(j, prefix);
  if (node.kind == NodeKind::Video) {
    node.file = sceneFile(j, "file", prefix, "do vídeo", true);
    node.loop = boolean(j, "loop", prefix, false);
    const std::string end = text(j, "end", prefix, "hold");
    if (end == "hold") node.end = VideoEnd::Hold;
    else if (end == "hide") node.end = VideoEnd::Hide;
    else fail(prefix + "end", "tem de ser \"hold\" ou \"hide\"");
    node.volume = number(j, "volume", prefix, 1, 0, 1);
    node.fps = number(j, "fps", prefix, 25, 1, 240);
    node.audio = sceneFile(j, "audio", prefix, "do áudio", false);
  }

  node.text = text(j, "text", prefix, "");
  node.field = text(j, "field", prefix, "");
  if (!node.field.empty() && !fieldIds.count(node.field)) fail(prefix + "field", "o campo \"" + node.field + "\" não existe");
  node.fontFamily = text(j, "fontFamily", prefix, node.fontFamily);
  if (node.fontFamily.empty()) fail(prefix + "fontFamily", "falta o nome da fonte");
  node.fontSize = number(j, "fontSize", prefix, node.fontSize, 1, 2000);
  node.fontWeight = integer(j, "fontWeight", prefix, node.fontWeight, 100, 900);
  node.color = color(j, "color", prefix, node.color);

  const std::string align = text(j, "align", prefix, "left");
  if (align == "left") node.align = TextAlign::Left;
  else if (align == "center") node.align = TextAlign::Center;
  else if (align == "right") node.align = TextAlign::Right;
  else fail(prefix + "align", "tem de ser \"left\", \"center\" ou \"right\"");
  node.maxWidth = number(j, "maxWidth", prefix, 0, 0, far);
  node.marquee = number(j, "marquee", prefix, 0, 0, 5000);
  if (node.marquee > 0 && node.kind != NodeKind::Text) fail(prefix + "marquee", "só um texto pode correr");
  if (node.marquee > 0 && node.maxWidth <= 0) fail(prefix + "marquee", "um texto só corre dentro de uma janela: falta o maxWidth");
  return node;
}

Property propertyFromName(const std::string& name, const std::string& path) {
  if (name == "opacity") return Property::Opacity;
  if (name == "offsetX") return Property::OffsetX;
  if (name == "offsetY") return Property::OffsetY;
  if (name == "scale") return Property::Scale;
  if (name == "clipLeft") return Property::ClipLeft;
  if (name == "clipRight") return Property::ClipRight;
  if (name == "clipTop") return Property::ClipTop;
  if (name == "clipBottom") return Property::ClipBottom;
  fail(path, "tem de ser \"opacity\", \"offsetX\", \"offsetY\", \"scale\", \"clipLeft\", \"clipRight\", \"clipTop\" ou \"clipBottom\"");
}

const char* propertyName(Property p) {
  switch (p) {
    case Property::Opacity:
      return "opacity";
    case Property::OffsetX:
      return "offsetX";
    case Property::OffsetY:
      return "offsetY";
    case Property::Scale:
      return "scale";
    case Property::ClipLeft:
      return "clipLeft";
    case Property::ClipRight:
      return "clipRight";
    case Property::ClipTop:
      return "clipTop";
    case Property::ClipBottom:
      return "clipBottom";
  }
  return "opacity";
}

Segment parseSegment(const json& segments, const char* name, const std::set<std::string>& nodeIds) {
  Segment segment;
  const json* j = find(segments, name);
  if (!j) return segment;
  const std::string prefix = std::string("segments.") + name + ".";
  if (!j->is_object()) fail(prefix.substr(0, prefix.size() - 1), "tem de ser um objeto");
  segment.duration = number(*j, "duration", prefix, 0, 0, 600);

  const json& tracks = arrayOf(*j, "tracks", prefix);
  for (std::size_t i = 0; i < tracks.size(); i++) {
    const std::string trackPrefix = prefix + "tracks[" + std::to_string(i) + "].";
    const json& t = tracks[i];
    if (!t.is_object()) fail(trackPrefix.substr(0, trackPrefix.size() - 1), "tem de ser um objeto");
    TrackBinding binding;
    binding.node = text(t, "node", trackPrefix, "*");
    if (binding.node != "*" && !nodeIds.count(binding.node)) fail(trackPrefix + "node", "o nó \"" + binding.node + "\" não existe");
    binding.property = propertyFromName(text(t, "property", trackPrefix, ""), trackPrefix + "property");

    const json& keys = arrayOf(t, "keys", trackPrefix);
    if (keys.empty()) fail(trackPrefix + "keys", "precisa de pelo menos uma chave");
    std::vector<Key> parsed;
    parsed.reserve(keys.size());
    for (std::size_t k = 0; k < keys.size(); k++) {
      const std::string keyPrefix = trackPrefix + "keys[" + std::to_string(k) + "].";
      if (!keys[k].is_object()) fail(keyPrefix.substr(0, keyPrefix.size() - 1), "tem de ser um objeto");
      Key key{};
      if (!find(keys[k], "t") || !find(keys[k], "v")) fail(keyPrefix.substr(0, keyPrefix.size() - 1), "precisa de \"t\" e \"v\"");
      key.t = number(keys[k], "t", keyPrefix, 0, 0, 600);
      key.v = number(keys[k], "v", keyPrefix, 0, -1e6, 1e6);
      try {
        key.ease = easingFromName(text(keys[k], "ease", keyPrefix, "linear"));
      } catch (const std::invalid_argument& e) {
        fail(keyPrefix + "ease", e.what());
      }
      parsed.push_back(key);
    }
    try {
      binding.track = Track(std::move(parsed));
    } catch (const std::invalid_argument& e) {
      fail(trackPrefix + "keys", e.what());
    }
    segment.tracks.push_back(std::move(binding));
  }
  return segment;
}

std::string colorText(Color c) {
  const auto byte = [](double v) { return static_cast<int>(std::lround(std::clamp(v, 0.0, 1.0) * 255.0)); };
  char buffer[16];
  if (byte(c.a) == 255) std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X", byte(c.r), byte(c.g), byte(c.b));
  else std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X%02X", byte(c.r), byte(c.g), byte(c.b), byte(c.a));
  return buffer;
}

ordered_json segmentJson(const Segment& segment) {
  ordered_json tracks = ordered_json::array();
  for (const TrackBinding& binding : segment.tracks) {
    ordered_json keys = ordered_json::array();
    for (const Key& key : binding.track.keys())
      keys.push_back({{"t", key.t}, {"v", key.v}, {"ease", std::string(easingName(key.ease))}});
    tracks.push_back({{"node", binding.node}, {"property", propertyName(binding.property)}, {"keys", std::move(keys)}});
  }
  return {{"duration", segment.duration}, {"tracks", std::move(tracks)}};
}

}  // namespace

Color parseColor(std::string_view hex) {
  const auto invalid = [&]() { return SceneError("cor inválida \"" + std::string(hex) + "\": use \"#RRGGBB\" ou \"#RRGGBBAA\""); };
  if ((hex.size() != 7 && hex.size() != 9) || hex[0] != '#') throw invalid();
  const auto digit = [&](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    throw invalid();
  };
  const auto channel = [&](std::size_t i) { return (digit(hex[i]) * 16 + digit(hex[i + 1])) / 255.0; };
  return Color{channel(1), channel(3), channel(5), hex.size() == 9 ? channel(7) : 1.0};
}

bool isValidSceneId(std::string_view id) {
  if (id.empty() || id.size() > 100) return false;
  if (id.find_first_of("/\\:*?\"<>|") != std::string_view::npos) return false;
  if (id.find("..") != std::string_view::npos) return false;
  if (id.front() == ' ' || id.back() == ' ' || id.back() == '.') return false;
  return std::none_of(id.begin(), id.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; });
}

Scene parseScene(std::string_view input) {
  json root;
  try {
    root = json::parse(input);
  } catch (const json::parse_error& e) {
    throw SceneError(std::string("JSON inválido: ") + e.what());
  }
  if (!root.is_object()) throw SceneError("a cena tem de ser um objeto JSON");

  const std::string top;
  if (text(root, "format", top, "") != "smartcg.scene") fail("format", "tem de ser \"smartcg.scene\"");
  const json* version = find(root, "version");
  if (!version || !version->is_number_integer() || version->get<long long>() != 1) fail("version", "esta versão só lê cenas da versão 1");

  Scene scene;
  scene.id = text(root, "id", top, "");
  if (!isValidSceneId(scene.id)) fail("id", "falta o id da cena, ou tem caracteres que não servem para um nome de pasta");
  scene.name = text(root, "name", top, scene.id);
  scene.width = integer(root, "width", top, scene.width, kMinSceneSide, kMaxSceneSide);
  scene.height = integer(root, "height", top, scene.height, kMinSceneSide, kMaxSceneSide);
  scene.defaultLayer = integer(root, "defaultLayer", top, scene.defaultLayer, 1, kMaxLayers);

  std::set<std::string> fieldIds;
  const json& fields = arrayOf(root, "fields", top);
  for (std::size_t i = 0; i < fields.size(); i++) {
    const std::string prefix = "fields[" + std::to_string(i) + "].";
    if (!fields[i].is_object()) fail(prefix.substr(0, prefix.size() - 1), "tem de ser um objeto");
    Field field;
    field.id = text(fields[i], "id", prefix, "");
    if (field.id.empty()) fail(prefix + "id", "falta o id do campo");
    if (!fieldIds.insert(field.id).second) fail(prefix + "id", "id repetido \"" + field.id + "\"");
    field.title = text(fields[i], "title", prefix, field.id);
    field.type = text(fields[i], "type", prefix, "text");
    if (field.type != "text") fail(prefix + "type", "só existe o tipo \"text\"");
    field.defaultValue = text(fields[i], "default", prefix, "");
    scene.fields.push_back(std::move(field));
  }

  std::set<std::string> nodeIds;
  const json& nodes = arrayOf(root, "nodes", top);
  for (std::size_t i = 0; i < nodes.size(); i++) {
    const std::string prefix = "nodes[" + std::to_string(i) + "].";
    Node node = parseNode(nodes[i], prefix, fieldIds);
    if (!nodeIds.insert(node.id).second) fail(prefix + "id", "id repetido \"" + node.id + "\"");
    scene.nodes.push_back(std::move(node));
  }

  if (const json* segments = find(root, "segments")) {
    if (!segments->is_object()) fail("segments", "tem de ser um objeto");
    scene.in = parseSegment(*segments, "in", nodeIds);
    scene.out = parseSegment(*segments, "out", nodeIds);
    scene.loop = parseSegment(*segments, "loop", nodeIds);
    if (!scene.loop.tracks.empty()) {
      if (scene.loop.duration <= 0) fail("segments.loop.duration", "o ciclo precisa de uma duração maior que 0");
      for (const TrackBinding& binding : scene.loop.tracks)
        if (binding.track.keys().back().t > scene.loop.duration)
          fail("segments.loop.tracks", "as chaves do ciclo não podem passar da duração (" + std::to_string(scene.loop.duration) + " s)");
    }
  }
  return scene;
}

std::string serializeScene(const Scene& scene) {
  ordered_json root = {{"format", "smartcg.scene"}, {"version", 1},          {"id", scene.id},
                       {"name", scene.name},        {"width", scene.width},  {"height", scene.height},
                       {"defaultLayer", scene.defaultLayer}};

  ordered_json fields = ordered_json::array();
  for (const Field& f : scene.fields) fields.push_back({{"id", f.id}, {"title", f.title}, {"type", f.type}, {"default", f.defaultValue}});
  root["fields"] = std::move(fields);

  ordered_json nodes = ordered_json::array();
  for (const Node& n : scene.nodes) {
    ordered_json j = {{"id", n.id}};
    j["kind"] = n.kind == NodeKind::Rect ? "rect" : n.kind == NodeKind::Image ? "image" : n.kind == NodeKind::Ellipse ? "ellipse" : n.kind == NodeKind::Video ? "video" : "text";
    if (!n.name.empty()) j["name"] = n.name;
    if (!n.visible) j["visible"] = false;
    j["x"] = n.x;
    j["y"] = n.y;
    j["width"] = n.width;
    j["height"] = n.height;
    j["opacity"] = n.opacity;
    switch (n.kind) {
      case NodeKind::Rect:
        j["fill"] = colorText(n.fill);
        j["radius"] = n.radius;
        break;
      case NodeKind::Ellipse:
        j["fill"] = colorText(n.fill);
        break;
      case NodeKind::Image:
        j["file"] = n.file;
        break;
      case NodeKind::Video:
        j["file"] = n.file;
        if (n.loop) j["loop"] = true;
        if (n.end == VideoEnd::Hide) j["end"] = "hide";
        if (n.volume != 1) j["volume"] = n.volume;
        if (n.fps != 25) j["fps"] = n.fps;
        if (!n.audio.empty()) j["audio"] = n.audio;
        break;
      case NodeKind::Text:
        j["text"] = n.text;
        if (!n.field.empty()) j["field"] = n.field;
        j["fontFamily"] = n.fontFamily;
        j["fontSize"] = n.fontSize;
        j["fontWeight"] = n.fontWeight;
        j["color"] = colorText(n.color);
        j["align"] = n.align == TextAlign::Left ? "left" : n.align == TextAlign::Center ? "center" : "right";
        if (n.maxWidth > 0) j["maxWidth"] = n.maxWidth;
        if (n.marquee > 0) j["marquee"] = n.marquee;
        break;
    }
    nodes.push_back(std::move(j));
  }
  root["nodes"] = std::move(nodes);
  root["segments"] = {{"in", segmentJson(scene.in)}, {"out", segmentJson(scene.out)}};
  if (scene.loop.duration > 0 || !scene.loop.tracks.empty()) root["segments"]["loop"] = segmentJson(scene.loop);
  return root.dump(2);
}

}  // namespace smartcg
