#pragma once

#include <smartcg/core/time.h>
#include <smartcg/render/gpu_device.h>
#include <smartcg/render/output_pass.h>

#include <cstdint>
#include <string>

namespace smartcg {

struct OutputStats {
  std::uint64_t delivered = 0, dropped = 0;
};

// Uma saída de vídeo: um ecrã, uma placa SDI, ou só um relógio.
class IOutput {
 public:
  virtual ~IOutput() = default;

  virtual std::string name() const = 0;
  virtual OutputContent content() const = 0;
  virtual FrameRate rate() const = 0;
  virtual int displayIndex() const { return 0; }  // número do ecrã; 0 se a saída não for um ecrã

  virtual bool start() = 0;
  virtual void stop() = 0;

  // Mostra o frame. Com waitForClock espera pelo instante certo (é esta saída que marca o ritmo).
  // Devolve false se a saída se perdeu; a partir daí lost() é true e present não faz nada.
  virtual bool present(ID3D11ShaderResourceView* composite, bool waitForClock) = 0;

  virtual bool lost() const = 0;       // de qualquer fio
  virtual OutputStats stats() const = 0;  // de qualquer fio
};

}  // namespace smartcg
