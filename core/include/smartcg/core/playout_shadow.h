#pragma once

#include <smartcg/core/layers.h>

#include <memory>
#include <vector>

namespace smartcg {

// A cópia que o fio de controlo guarda do que pediu para cada camada: a cena, os campos já juntos e os
// recursos preparados. Serve para um `update` saber que texto desenhar sem perguntar ao fio de render.
// Segue os pedidos, não o relógio: uma camada que já saiu do ar continua aqui até ao pedido seguinte.
class PlayoutShadow {
 public:
  struct Entry {
    std::shared_ptr<const Scene> scene;
    FieldValues fields;
    std::shared_ptr<const LayerResources> resources;
  };

  explicit PlayoutShadow(int layers = 20);

  const Entry* at(int layer) const;                                 // nullptr se estiver vazia ou fora de 1..N
  void set(int layer, Entry entry);                                 // fora de 1..N não faz nada
  FieldValues merged(int layer, const FieldValues& changes) const;  // os campos da camada com `changes` por cima
  void clear(int layer);
  void clearAll();

 private:
  std::vector<Entry> entries_;
};

}  // namespace smartcg
