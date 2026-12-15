#pragma once

// O gateway MOS: aplica as mensagens de um sistema de redação (NCS) aos alinhamentos do Smart CG Pro e diz a
// resposta a dar. Cada alinhamento do NCS ("running order") é um alinhamento do projeto do MOS; os ids do MOS
// (história, item) ligam-se aos ids dos itens num mapa que se grava em estado/mos.json.
// Usar sempre do mesmo fio que a mesa de operação.

#include <smartcg/core/mos.h>
#include <smartcg/core/project_store.h>
#include <smartcg/core/rundown_desk.h>

#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

class MosGateway {
 public:
  struct Outcome {
    std::string reply{};   // em UTF-8; vazio: não há resposta a dar
    std::string what{};    // o que chegou, para o registo
    std::string result{};  // "ok" ou o motivo de não se ter cumprido
    bool changed = false;  // o alinhamento mudou: quem tem a sessão deve gravá-la
  };

  MosGateway(RundownDesk& desk, ProjectStore& store, MosConfig config, std::filesystem::path stateFile);

  void setConfig(MosConfig config) { config_ = std::move(config); }
  const MosConfig& config() const { return config_; }

  // Uma mensagem MOS já em UTF-8. `isoTime` e `version` entram nas respostas de batimento e de identificação.
  Outcome handle(std::string_view xml, std::string_view isoTime, std::string_view version);

  // Os alinhamentos do NCS que o gateway conhece, para o estado: { "project": "...", "ros": [ ... ] }
  std::string statusJson() const;

 private:
  struct ItemRef {
    std::string mosId{}, rundownId{}, scene{};
  };
  struct StoryState {
    std::string id{}, slug{};
    std::vector<ItemRef> items{};
  };
  struct RoState {
    std::string slug{}, rundown{};
    std::vector<StoryState> stories{};
  };

  std::string ensureProject();
  void apply(const MosMessage& message, Rundown& rundown, RoState& state);
  RundownItem build(const MosItem& item, std::string& scene) const;
  void spliceItems(Rundown& rundown, StoryState& story, std::size_t at, std::size_t removeCount, const std::vector<MosItem>& incoming);
  void syncOrder(Rundown& rundown, RoState& state);
  void saveState() const;
  void loadState();

  RundownDesk& desk_;
  ProjectStore& store_;
  MosConfig config_;
  std::filesystem::path stateFile_;
  std::string project_{};  // o id do projeto do MOS
  std::map<std::string, RoState> ros_{};
};

}  // namespace smartcg
