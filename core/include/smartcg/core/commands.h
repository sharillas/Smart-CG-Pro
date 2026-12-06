#pragma once

#include <smartcg/core/layers.h>

#include <cstddef>
#include <memory>
#include <mutex>
#include <vector>

namespace smartcg {

// Um pedido para o fio de render.
struct Command {
  enum class Type { Take, Out, Update, Clear, ClearAll, Restore } type;
  int layer = 0;
  std::shared_ptr<const Scene> scene{};
  FieldValues fields{};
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

// Executa o comando nas camadas. Um comando com camada inválida ou sem cena é ignorado, não lança.
void apply(LayerStack& stack, const Command& c);

}  // namespace smartcg
