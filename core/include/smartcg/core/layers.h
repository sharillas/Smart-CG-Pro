#pragma once

#include <smartcg/core/scene.h>

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace smartcg {

enum class LayerState { Empty, In, Hold, Out };

struct LayerSlot {
  int layer = 0;                       // 1 = atrás
  LayerState state = LayerState::Empty;
  std::shared_ptr<const Scene> scene;
  FieldValues fields;
  double t = 0;                        // segundos desde que entrou no estado atual
  std::uint64_t revision = 0;          // sobe quando a cena ou os campos mudam
};

// As camadas do programa e o seu ciclo: entrada, permanência, saída.
// Uma camada fora de 1..count lança std::out_of_range.
class LayerStack {
 public:
  explicit LayerStack(int count = 20);

  int count() const { return static_cast<int>(slots_.size()); }

  void take(int layer, std::shared_ptr<const Scene> scene, FieldValues fields);     // qualquer estado → In, t = 0
  void out(int layer);                                                              // In/Hold → Out; Empty e Out não mudam
  void update(int layer, FieldValues fields);                                       // só em In/Hold; junta aos campos que já lá estão
  void clear(int layer);                                                            // imediato
  void clearAll();
  void restore(int layer, std::shared_ptr<const Scene> scene, FieldValues fields);  // direto para Hold

  void advance(double dt);                                                          // não aloca memória

  std::span<const LayerSlot> slots() const { return slots_; }                       // da camada 1 à última

 private:
  LayerSlot& slot(int layer);
  void put(int layer, std::shared_ptr<const Scene> scene, FieldValues fields, LayerState state);
  static void empty(LayerSlot& slot);

  std::vector<LayerSlot> slots_;
  std::uint64_t nextRevision_ = 1;
};

}  // namespace smartcg
