#pragma once

#include <smartcg/core/layers.h>

#include <cstddef>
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

// Limites de um pedido: um campo desmedido pararia o render enquanto o texto é desenhado.
inline constexpr int kMaxFields = 64;
inline constexpr std::size_t kMaxFieldLength = 2000;  // bytes de UTF-8 por campo

PlayoutRequest parsePlayout(std::string_view json, int maxLayers);  // lança ProtocolError(400, …)

struct LayerInfo {
  int layer;
  std::string scene;
  std::string state;  // "in" "hold" "out"
  FieldValues fields;
};

struct OutputInfo {
  std::string name;
  std::string content;      // "fill" "fill-straight" "key" "preview" "fill+key" "fill+key-straight"
  std::string status;       // "ok" "perdida"
  int display = 0;          // número do ecrã; 0 se a saída não for um ecrã
  std::string kind{};       // "display" "sdi" "clock"
  std::string format{};     // "1080i50"; vazio se não se aplica
  std::string reference{};  // "locked" "unlocked"; vazio se a saída não tem referência
  int device = 0;           // número da placa SDI; 0 se a saída não for SDI
  std::uint64_t late = 0, dropped = 0;  // frames que saíram atrasados e frames que não saíram
  std::string color = "rec709", range = "full";  // a norma de cor e a gama do sinal
};

struct EngineStatus {
  std::string version{};
  int width = 0, height = 0, maxLayers = 0;
  double fps = 0, renderMs = 0;
  std::uint64_t framesDelivered = 0, framesDropped = 0;
  std::vector<LayerInfo> layers{};
  std::vector<OutputInfo> outputs{};
  std::vector<std::string> outputProblems{};  // saídas pedidas que não abriram, e porquê
  std::string adapter{};  // nome da placa gráfica
  // A zona de memória com as imagens dos monitores (ver monitor_frame.h); nome vazio se não existe.
  std::string monitorsName{};
  int monitorsWidth = 0, monitorsHeight = 0;
};

std::string statusJson(const EngineStatus& status);

std::vector<LayerInfo> layerInfos(std::span<const LayerSlot> slots);  // só camadas não vazias

}  // namespace smartcg
