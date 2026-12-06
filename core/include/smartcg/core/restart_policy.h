#pragma once

#include <vector>

namespace smartcg {

// Códigos de saída do motor que a guarda conhece.
inline constexpr int kExitOk = 0;      // fecho pedido
inline constexpr int kExitConfig = 2;  // porta ocupada ou pasta inválida: não vale a pena relançar
inline constexpr int kExitGpuLost = 3; // placa gráfica perdida: relançar

// Decide se o motor volta a ser lançado depois de sair.
class RestartPolicy {
 public:
  enum class Decision { Restart, GiveUp, Stop };

  explicit RestartPolicy(int maxRestarts = 5, double windowSeconds = 60);

  // 0 e 2 → Stop. Outro código → Restart, ou GiveUp quando já houve `maxRestarts` relançamentos na janela.
  Decision onExit(int exitCode, double nowSeconds);

 private:
  int maxRestarts_;
  double window_;
  std::vector<double> restarts_;
};

}  // namespace smartcg
