#pragma once

#include <smartcg/core/layers.h>

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

// Pedido recusado; `status` é o código HTTP a devolver.
struct ProtocolError : std::runtime_error {
  int status;
  ProtocolError(int status, const std::string& message);
};

// Pedido de playout: {"command":"play"|"stop"|"update","scene":"<id>","layer":10,"fields":{"f0":"…"}}.
// `fields` aceita também [{"field":"f0","value":"…"}]. Num play sem `layer`, layer fica 0: usa-se a camada da cena.
struct PlayoutRequest {
  enum class Kind { Play, Stop, Update } kind;
  std::string scene{};
  int layer = 0;
  FieldValues fields{};
};

PlayoutRequest parsePlayout(std::string_view json, int maxLayers);  // lança ProtocolError(400, …)

struct LayerInfo {
  int layer;
  std::string scene;
  std::string state;  // "in" "hold" "out"
  FieldValues fields;
};

struct OutputInfo {
  std::string name;
  std::string content;  // "fill" "fill-straight" "key" "preview"
  std::string status;   // "ok" "perdida"
};

struct EngineStatus {
  std::string version{};
  int width = 0, height = 0, maxLayers = 0;
  double fps = 0, renderMs = 0;
  std::uint64_t framesDelivered = 0, framesDropped = 0;
  std::vector<LayerInfo> layers{};
  std::vector<OutputInfo> outputs{};
  std::string adapter{};  // nome da placa gráfica
};

std::string statusJson(const EngineStatus& status);

std::vector<LayerInfo> layerInfos(std::span<const LayerSlot> slots);  // só camadas não vazias

}  // namespace smartcg
