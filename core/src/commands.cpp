#include <smartcg/core/commands.h>

#include <exception>
#include <utility>

namespace smartcg {

CommandQueue::CommandQueue(std::size_t capacity) : capacity_(capacity) { pending_.reserve(capacity_); }

bool CommandQueue::push(Command c) {
  const std::lock_guard lock(mutex_);
  if (pending_.size() >= capacity_) return false;
  pending_.push_back(std::move(c));
  return true;
}

void CommandQueue::drainInto(std::vector<Command>& out) {
  out.clear();
  const std::lock_guard lock(mutex_);
  if (pending_.empty()) return;
  // Troca os dois vetores: o fio de render nunca aloca, e a ordem mantém-se.
  pending_.swap(out);
}

void apply(LayerStack& stack, Command&& c) {
  try {
    switch (c.type) {
      case Command::Type::Take:
        stack.take(c.layer, std::move(c.scene), std::move(c.fields), std::move(c.resources));
        break;
      case Command::Type::Out:
        stack.out(c.layer);
        break;
      case Command::Type::Update:
        stack.update(c.layer, std::move(c.fields), std::move(c.resources));
        break;
      case Command::Type::Clear:
        stack.clear(c.layer);
        break;
      case Command::Type::ClearAll:
        stack.clearAll();
        break;
      case Command::Type::Restore:
        stack.restore(c.layer, std::move(c.scene), std::move(c.fields), std::move(c.resources));
        break;
      case Command::Type::Preview:
      case Command::Type::Editor:
        break;  // a antevisão e o palco do editor não são camadas do programa
    }
  } catch (const std::exception&) {
    // Pedido impossível (camada fora dos limites, cena em falta): fica sem efeito.
  }
}

}  // namespace smartcg
