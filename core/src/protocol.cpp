#include <smartcg/core/protocol.h>

#include <nlohmann/json.hpp>
#include <smartcg/core/scene_json.h>

namespace smartcg {
namespace {

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

[[noreturn]] void refuse(const std::string& message) { throw ProtocolError(400, message); }

std::string fieldValue(const json& v, const std::string& id) {
  if (v.is_string()) return v.get<std::string>();
  if (v.is_null()) return "";
  if (v.is_boolean()) return v.get<bool>() ? "true" : "false";
  if (v.is_number()) return v.dump();
  refuse("o valor do campo \"" + id + "\" tem de ser texto ou número");
}

FieldValues parseFields(const json& root) {
  FieldValues fields;
  const auto it = root.find("fields");
  if (it == root.end() || it->is_null()) return fields;
  if (it->is_object()) {
    for (const auto& [id, value] : it->items()) fields[id] = fieldValue(value, id);
  } else if (it->is_array()) {
    for (const json& entry : *it) {
      if (!entry.is_object() || !entry.contains("field") || !entry["field"].is_string())
        refuse("cada entrada de \"fields\" precisa de \"field\" e \"value\"");
      const std::string id = entry["field"].get<std::string>();
      fields[id] = entry.contains("value") ? fieldValue(entry["value"], id) : "";
    }
  } else {
    refuse("\"fields\" tem de ser um objeto ou uma lista");
  }
  if (fields.size() > static_cast<std::size_t>(kMaxFields)) refuse("campos demais: o máximo é " + std::to_string(kMaxFields));
  for (const auto& [id, value] : fields)
    if (value.size() > kMaxFieldLength)
      refuse("o campo \"" + id + "\" é grande demais: o máximo é " + std::to_string(kMaxFieldLength) + " bytes");
  return fields;
}

// 0 quando falta e não é obrigatória.
int parseLayer(const json& root, int maxLayers, bool required) {
  const auto it = root.find("layer");
  if (it == root.end() || it->is_null()) {
    if (required) refuse("falta a camada (\"layer\")");
    return 0;
  }
  if (!it->is_number_integer()) refuse("\"layer\" tem de ser um número inteiro");
  const auto layer = it->get<long long>();
  if (layer < 1 || layer > maxLayers) refuse("a camada tem de estar entre 1 e " + std::to_string(maxLayers));
  return static_cast<int>(layer);
}

const char* stateName(LayerState state) {
  switch (state) {
    case LayerState::In:
      return "in";
    case LayerState::Hold:
      return "hold";
    case LayerState::Out:
      return "out";
    case LayerState::Empty:
      break;
  }
  return "empty";
}

}  // namespace

ProtocolError::ProtocolError(int status_, const std::string& message) : std::runtime_error(message), status(status_) {}

PlayoutRequest parsePlayout(std::string_view input, int maxLayers) {
  const json root = json::parse(input, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded()) refuse("o pedido não é JSON válido");
  if (!root.is_object()) refuse("o pedido tem de ser um objeto JSON");

  const auto command = root.find("command");
  if (command == root.end() || !command->is_string()) refuse("falta o comando (\"command\"): play, stop ou update");
  const std::string name = command->get<std::string>();

  PlayoutRequest request{PlayoutRequest::Kind::Play};
  if (name == "play") {
    request.kind = PlayoutRequest::Kind::Play;
    const auto scene = root.find("scene");
    if (scene == root.end() || !scene->is_string()) refuse("falta a cena (\"scene\")");
    request.scene = scene->get<std::string>();
    if (!isValidSceneId(request.scene)) refuse("o id da cena não é válido");
    request.layer = parseLayer(root, maxLayers, /*required=*/false);
  } else if (name == "stop") {
    request.kind = PlayoutRequest::Kind::Stop;
    request.layer = parseLayer(root, maxLayers, /*required=*/true);
  } else if (name == "update") {
    request.kind = PlayoutRequest::Kind::Update;
    request.layer = parseLayer(root, maxLayers, /*required=*/true);
  } else {
    refuse("comando desconhecido \"" + name + "\": use play, stop ou update");
  }
  request.fields = parseFields(root);
  return request;
}

std::vector<LayerInfo> layerInfos(std::span<const LayerSlot> slots) {
  std::vector<LayerInfo> infos;
  for (const LayerSlot& slot : slots) {
    if (slot.state == LayerState::Empty || !slot.scene) continue;
    infos.push_back({slot.layer, slot.scene->id, stateName(slot.state), slot.fields});
  }
  return infos;
}

std::string statusJson(const EngineStatus& status) {
  ordered_json layers = ordered_json::array();
  for (const LayerInfo& layer : status.layers)
    layers.push_back({{"layer", layer.layer}, {"scene", layer.scene}, {"state", layer.state}, {"fields", layer.fields}});
  ordered_json outputs = ordered_json::array();
  for (const OutputInfo& output : status.outputs)
    outputs.push_back({{"name", output.name},       {"content", output.content},     {"status", output.status}, {"display", output.display},
                       {"kind", output.kind},       {"format", output.format},       {"reference", output.reference},
                       {"device", output.device},   {"late", output.late},           {"dropped", output.dropped},
                       {"color", output.color},     {"range", output.range}});

  const ordered_json root = {
      {"name", "Smart CG Pro"},
      {"version", status.version},
      {"resolution", {{"width", status.width}, {"height", status.height}}},
      {"maxLayers", status.maxLayers},
      {"fps", status.fps},
      {"renderMs", status.renderMs},
      {"frames", {{"delivered", status.framesDelivered}, {"dropped", status.framesDropped}}},
      {"adapter", status.adapter},
      {"layers", std::move(layers)},
      {"outputs", std::move(outputs)},
      {"outputProblems", status.outputProblems},
      {"monitors", {{"name", status.monitorsName}, {"width", status.monitorsWidth}, {"height", status.monitorsHeight}}},
  };
  return root.dump(-1, ' ', false, json::error_handler_t::replace);
}

}  // namespace smartcg
