#pragma once

#include <smartcg/core/scene.h>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace smartcg {

enum class LayerState { Empty, In, Hold, Out };

// O que a camada precisa para ser desenhada (texturas já prontas). Quem desenha sabe o tipo concreto;
// aqui só se guarda e se passa adiante. É preparado fora do fio de render e chega com o comando.
struct LayerResources {
  virtual ~LayerResources() = default;
};

struct LayerSlot {
  int layer = 0;                       // 1 = atrás
  LayerState state = LayerState::Empty;
  std::shared_ptr<const Scene> scene;
  FieldValues fields;
  double t = 0;                        // segundos desde que entrou no estado atual
  double age = 0;                      // segundos desde que a camada foi tomada: o relógio dos vídeos, que não recomeça a cada estado
  std::uint64_t revision = 0;          // sobe quando a cena ou os campos mudam
  std::shared_ptr<const LayerResources> resources;  // sem recursos a camada não é desenhada
};

// As camadas do programa e o seu ciclo: entrada, permanência, saída.
// Uma camada fora de 1..count lança std::out_of_range.
class LayerStack {
 public:
  explicit LayerStack(int count = 20);

  int count() const { return static_cast<int>(slots_.size()); }

  using Resources = std::shared_ptr<const LayerResources>;

  void take(int layer, std::shared_ptr<const Scene> scene, FieldValues fields, Resources resources = nullptr);     // qualquer estado → In, t = 0
  void out(int layer);                                                              // In/Hold → Out; Empty e Out não mudam
  // Só em In/Hold; junta aos campos que já lá estão. Sem recursos novos ficam os que a camada tinha.
  void update(int layer, FieldValues fields, Resources resources = nullptr);
  void clear(int layer);                                                            // imediato
  void clearAll();
  void restore(int layer, std::shared_ptr<const Scene> scene, FieldValues fields, Resources resources = nullptr);  // direto para Hold

  void advance(double dt);                                                          // não aloca memória

  std::span<const LayerSlot> slots() const { return slots_; }                       // da camada 1 à última

 private:
  LayerSlot& slot(int layer);
  void put(int layer, std::shared_ptr<const Scene> scene, FieldValues fields, Resources resources, LayerState state);
  static void empty(LayerSlot& slot);

  std::vector<LayerSlot> slots_;
  std::uint64_t nextRevision_ = 1;
};

}  // namespace smartcg
