#pragma once

#include <smartcg/core/layers.h>

#include <cstddef>
#include <memory>
#include <mutex>
#include <vector>

namespace smartcg {

// Um pedido para o fio de render.
struct Command {
  // Preview e Editor não são das camadas do programa: põem (ou, sem cena, tiram) o grafismo da antevisão e o
  // do palco do editor. Em Preview `layer` não conta; em Editor diz o segmento a mostrar (0 entrada,
  // 1 permanência, 2 saída) e `t` o instante dentro dele.
  enum class Type { Take, Out, Update, Clear, ClearAll, Restore, Preview, Editor } type;
  int layer = 0;
  std::shared_ptr<const Scene> scene{};
  FieldValues fields{};
  std::shared_ptr<const LayerResources> resources{};  // o que a camada precisa para ser desenhada, já pronto
  double t = 0;                                       // só para Editor
};

// Fila limitada entre os fios de controlo e o fio de render. Quando está cheia recusa, não cresce.
class CommandQueue {
 public:
  explicit CommandQueue(std::size_t capacity = 1024);

  bool push(Command c);                       // false se a fila estiver cheia; seguro entre fios
  void drainInto(std::vector<Command>& out);  // esvazia para `out` (limpo antes); chamado pelo fio de render, não aloca

 private:
  const std::size_t capacity_;
  std::mutex mutex_;
  std::vector<Command> pending_;
};

// Executa o comando nas camadas, passando-lhes a cena, os campos e os recursos (o comando fica vazio).
// Um comando com camada inválida ou sem cena é ignorado, não lança. Preview e Editor não mexem nas camadas: ficam sem efeito.
void apply(LayerStack& stack, Command&& c);

}  // namespace smartcg
