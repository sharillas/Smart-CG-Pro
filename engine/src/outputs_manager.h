#pragma once

#include <string>
#include <vector>

#include "frame_loop.h"
#include "output_factory.h"

namespace smartcg {

// Abre, troca e fecha as saídas do motor a partir do que é pedido. Uma saída cujo pedido não muda fica
// como está, sem fechar nem perder frames: mexer num ecrã não tira do ar a placa SDI.
// Usar sempre do mesmo fio (o dos pedidos).
class OutputsManager {
 public:
  OutputsManager(GpuDevice& gpu, FrameLoop& loop, SdiBackend sdi);

  // As saídas com que o motor arranca. As que não abrirem ficam de fora, com o motivo devolvido e posto no
  // estado, mas continuam pedidas: quem as vir pode tentar outra vez.
  std::vector<std::string> startWith(const std::vector<EngineConfig::OutputSpec>& specs);

  struct Result {
    int status = 200;  // 200, ou 500 se uma saída não abriu
    std::string error;
  };
  // Aplica um pedido já validado. Se uma saída nova não abrir, nada muda (uma placa que tenha sido fechada
  // para a reabrir com outro pedido volta ao que estava) e devolve o motivo.
  Result apply(const std::vector<EngineConfig::OutputSpec>& specs);

  const std::vector<EngineConfig::OutputSpec>& applied() const { return applied_; }  // o que está pedido
  const SdiBackend& sdi() const { return sdi_; }

 private:
  struct Live {
    EngineConfig::OutputSpec spec;
    IOutput* output;  // do ciclo de frames; só esta classe as troca, por isso vive enquanto estiver nesta lista
  };
  std::unique_ptr<IOutput> open(const EngineConfig::OutputSpec& spec, std::string& problem);

  GpuDevice& gpu_;
  FrameLoop& loop_;
  SdiBackend sdi_;
  std::vector<Live> live_;
  std::vector<EngineConfig::OutputSpec> applied_;
};

}  // namespace smartcg
