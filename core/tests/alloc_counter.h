#pragma once

#include <cstddef>

// Conta as alocações de memória (operator new) feitas pelo fio atual.
// Só funciona em executáveis de teste que compilem alloc_counter.cpp.
std::size_t threadAllocCount();

// Alocações do fio atual desde que o objeto foi criado.
struct AllocScope {
  AllocScope() : start_(threadAllocCount()) {}
  std::size_t count() const { return threadAllocCount() - start_; }

 private:
  std::size_t start_;
};
