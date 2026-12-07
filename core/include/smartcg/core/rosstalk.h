#pragma once

// RossTalk (Ross Video) sobre TCP: linhas de texto que dizem que botão foi carregado. Só se leem os pedidos de
// disparo, "GPI n" e "CC banco:página:botão"; o que cada um faz decide-se nas ligações.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

inline constexpr std::size_t kMaxRossTalkLine = 256;

// Uma linha na forma canónica ("GPI 3", "CC 1:2:3": maiúsculas, um espaço, números sem zeros à esquerda);
// vazio se não é um disparo que se perceba.
std::optional<std::string> parseRossTalkLine(std::string_view line);

// Junta o que chega da ligação TCP, aos bocados, e devolve os disparos completos (formas canónicas).
class RossTalkReader {
 public:
  std::vector<std::string> feed(std::string_view bytes);
  int rejected() const { return rejected_; }  // linhas que não se perceberam ou eram compridas demais

 private:
  std::string line_{};
  bool discarding_ = false;  // a linha atual já passou do limite: deita-se fora até ao fim dela
  int rejected_ = 0;
};

}  // namespace smartcg
