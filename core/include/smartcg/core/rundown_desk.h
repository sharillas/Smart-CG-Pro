#pragma once

#include <smartcg/core/data.h>
#include <smartcg/core/journal.h>
#include <smartcg/core/project_store.h>
#include <smartcg/core/protocol.h>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace smartcg {

// O que a mesa precisa de saber de uma cena.
struct SceneFacts {
  bool exists = false;
  std::string name{};
  std::string error{};  // a cena existe mas não pode ir para o ar, e porquê
  int defaultLayer = 10;
  std::vector<std::pair<std::string, std::string>> fields{};  // id e valor por omissão, pela ordem da cena
};

// O que a mesa pede ao motor. `status` segue os códigos HTTP do playout (200, 404, 422, 503).
struct PlayoutPort {
  struct Result {
    int status = 200;
    std::string error{};
  };
  virtual ~PlayoutPort() = default;
  virtual Result play(const std::string& scene, int layer, const FieldValues& fields) = 0;
  virtual Result update(int layer, const FieldValues& fields) = 0;
  virtual Result stop(int layer) = 0;
  virtual Result clearAll() = 0;  // tira tudo do ar, de imediato
  virtual Result preview(const std::string& scene, const FieldValues& fields) = 0;  // cena vazia: antevisão vazia
  virtual SceneFacts sceneFacts(const std::string& scene) = 0;
};

// Durante este tempo depois de um item entrar, o estado publicado pelo motor pode ainda não o mostrar:
// só depois se confia nele para saber se o item continua no ar.
inline constexpr double kTakeGrace = 0.5;

// A mesa de operação: o alinhamento aberto, o item da antevisão, o último que entrou e que item está em cada
// camada. Recebe os comandos da API, fala com o motor pela porta e grava o alinhamento a cada alteração.
// Usar sempre do mesmo fio. `now` é um relógio em segundos que só anda para a frente.
class RundownDesk {
 public:
  RundownDesk(ProjectStore& store, PlayoutPort& port, int maxLayers);

  // As fontes de dados, para trocar os modelos {{fonte.caminho}} dos campos por valores ao pôr no ar, na antevisão
  // e no Atualizar. Chamar antes de start(). Sem fontes (ou nulo) o texto vai tal como está.
  void setData(const DataStore* data) { data_ = data; }
  // Os dados mudaram (a revisão do DataStore subiu): o que está no ar com modelos recebe um update, sem repetir
  // a animação, e só se o texto ficou diferente; a antevisão refaz-se. Um update recusado repete-se da próxima vez.
  void dataChanged(double now);

  // Abre o alinhamento que a sessão gravada diz; se já não existir, o primeiro que houver; sem nenhum, cria o
  // projeto "Evento". `restored` são as camadas que o motor repôs do diário: voltam a ficar ligadas aos itens
  // que lá estavam, e os que saem sozinhos recomeçam a contagem.
  void start(std::string_view sessionJson, std::span<const JournalEntry> restored, double now);

  // POST /api/rundown e POST /api/projects: o corpo do pedido em JSON; devolve o corpo da resposta.
  // Lançam RundownError com o código HTTP e o motivo. Um pedido recusado não muda nada.
  std::string command(std::string_view body, double now);
  std::string projectsCommand(std::string_view body, double now);

  // Muda um alinhamento por fora do operador (o MOS): se for o que está aberto, a mudança faz-se nele sem tirar nada do ar,
  // e o item da antevisão e a antevisão acompanham; senão altera-se o ficheiro. Grava antes de ficar com a alteração;
  // lança RundownError se a mudança ou a gravação falharem, e nesse caso nada muda.
  void changeRundown(const std::string& project, const std::string& rundown, const std::function<void(Rundown&)>& change);
  bool isOpen(const std::string& project, const std::string& rundown) const { return project == project_ && rundown == rundownId_; }
  SceneFacts sceneFacts(const std::string& scene) { return port_.sceneFacts(scene); }
  int maxLayers() const { return maxLayers_; }

  std::string json(double now) const;  // GET /api/rundown
  std::string projectsJson() const;    // GET /api/projects
  std::string sessionJson() const;     // o que se grava em estado/sessao.json

  // Sobe sempre que o que json() devolve muda (sem contar com os tempos que faltam).
  std::uint64_t revision() const { return revision_; }

  // A chamar várias vezes por segundo com as camadas do estado do motor: deixa de dar por "no ar" os itens
  // cuja camada ficou vazia e tira do ar os que chegaram ao fim do seu tempo.
  void tick(std::span<const LayerInfo> layers, double now);
  void playedOutside(int layer);  // a API pôs outro grafismo nesta camada, sem passar pelo alinhamento
  void clearedOutside();          // limpou-se tudo
  // Uma cena foi gravada, criada ou apagada: a antevisão refaz-se se for a do item escolhido, e quem
  // tiver o alinhamento volta a recebê-lo (o nome e os campos da cena podem ter mudado).
  void sceneChanged(const std::string& scene);

 private:
  struct OnAir {
    std::string item{}, scene{};
    FieldValues fields{};     // os campos que foram para o ar, já com os modelos trocados pelos valores
    FieldValues templates{};  // os campos do item tal como estavam: com os modelos, para os refazer
    double takenAt = 0;
    double endsAt = 0;     // 0: fica até ser tirado
    bool leaving = false;
  };
  struct Removed {
    RundownItem item{};
    int index = 0;
  };

  void openRundown(const std::string& project, const std::string& rundown, Rundown content);
  void take(const RundownItem& item, bool advance, double now);
  void out(const std::string& item);
  bool onAir(const std::string& item, bool* leaving = nullptr) const;
  void refreshPreview();
  FieldValues expanded(const FieldValues& fields) const;  // os modelos trocados pelos valores
  std::string idAfter(const std::string& item) const;

  ProjectStore& store_;
  PlayoutPort& port_;
  const DataStore* data_ = nullptr;
  int maxLayers_;

  std::string project_{}, projectName_{}, rundownId_{};
  Rundown rundown_{};
  std::string cursor_{}, lastTaken_{};
  std::map<int, OnAir> onAir_{};
  std::optional<Removed> removed_{};
  std::string previewScene_{}, previewError_{};
  FieldValues previewFields_{};
  bool previewSent_ = false;
  std::uint64_t revision_ = 1;
};

}  // namespace smartcg
