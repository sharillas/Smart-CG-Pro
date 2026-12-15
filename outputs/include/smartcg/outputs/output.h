#pragma once

#include <smartcg/core/time.h>
#include <smartcg/render/gpu_device.h>
#include <smartcg/render/output_pass.h>

#include <cstdint>
#include <string>

namespace smartcg {

// O estado da referência (genlock) de uma saída.
enum class Reference { NotApplicable, Unlocked, Locked };

struct OutputStats {
  std::uint64_t delivered = 0;  // frames que saíram
  std::uint64_t dropped = 0;    // frames que não chegaram a sair
  std::uint64_t late = 0;       // frames que saíram fora do instante marcado
  Reference reference = Reference::NotApplicable;
};

enum class OutputKind { Clock, Display, Sdi };

// Uma saída de vídeo: um ecrã, uma placa SDI, ou só um relógio.
class IOutput {
 public:
  virtual ~IOutput() = default;

  virtual std::string name() const = 0;
  virtual OutputContent content() const = 0;
  virtual FrameRate rate() const = 0;             // a cadência dos passos do motor (em entrelaçado, a dos campos)
  virtual OutputKind kind() const = 0;
  virtual int displayIndex() const { return 0; }  // número do ecrã; 0 se a saída não for um ecrã
  virtual int deviceIndex() const { return 0; }   // número da placa SDI; 0 se a saída não for SDI
  virtual std::string format() const { return {}; }  // "1080i50"; vazio se não se aplica
  virtual OutputColor color() const { return {}; }    // a norma de cor e a gama do sinal que sai

  // Entre várias saídas, marca o ritmo a de maior prioridade: uma placa SDI antes de um ecrã, um ecrã antes do relógio.
  virtual int clockPriority() const { return kind() == OutputKind::Sdi ? 2 : kind() == OutputKind::Display ? 1 : 0; }

  virtual bool start() = 0;
  virtual void stop() = 0;

  // Mostra o frame. Com waitForClock espera pelo instante certo (é esta saída que marca o ritmo).
  // Devolve false se a saída se perdeu; a partir daí lost() é true e present não faz nada.
  virtual bool present(ID3D11ShaderResourceView* composite, bool waitForClock) = 0;

  // Chamado pelo ciclo de frames, no fio de render, quando dá por esta saída perdida: a saída larga o que
  // ainda segura (uma placa SDI deixa de pôr o último frame no ar). Depois disto continua a dizer-se perdida.
  virtual void afterLoss() {}

  virtual bool lost() const = 0;       // de qualquer fio
  virtual OutputStats stats() const = 0;  // de qualquer fio
};

}  // namespace smartcg
