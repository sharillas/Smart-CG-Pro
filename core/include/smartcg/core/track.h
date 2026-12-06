#pragma once

#include <smartcg/core/easing.h>

#include <vector>

namespace smartcg {

// Uma chave de animação. `ease` é a curva usada para chegar a esta chave.
struct Key {
  double t;
  double v;
  Easing ease = Easing::Linear;
};

// Valor ao longo do tempo, definido por chaves com tempos crescentes.
class Track {
 public:
  Track() = default;
  explicit Track(std::vector<Key> keys);  // lança std::invalid_argument se os tempos não forem crescentes

  bool empty() const { return keys_.empty(); }
  double at(double t) const;  // antes da primeira chave vale a primeira; depois da última, a última
  const std::vector<Key>& keys() const { return keys_; }

 private:
  std::vector<Key> keys_;
};

}  // namespace smartcg
