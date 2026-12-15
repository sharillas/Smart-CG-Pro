#pragma once

#include <smartcg/core/video_format.h>
#include <smartcg/outputs/sdi.h>

#include <memory>
#include <string>

#include "decklink_api.h"

namespace smartcg {

// Saída por uma placa DeckLink, com Fill & Key feito pelo keyer da placa: o motor entrega um frame BGRA
// com alfa e a placa separa-o (keyer externo: fill num conector, key noutro) ou sobrepõe-no ao sinal que
// lhe entra (keyer interno).
//
// Reprodução agendada: há sempre `queue` frames à frente na placa. Quando a saída marca o ritmo, `present`
// espera por lugar nessa fila, e é assim que o relógio da placa passa a ser o do motor. Em entrelaçado o
// motor dá um passo por campo e dois passos fazem um frame.
//
// A saída perde-se se a reprodução parar sem ser pedida, se agendar um frame falhar, ou se a placa deixar
// de responder. Uma saída perdida larga a placa: o keyer e a saída de vídeo desligam-se, para o último
// frame não ficar no ar. `start`, `stop` e `present` chamam-se de um fio de cada vez; `lost` e `stats` de qualquer um.
class DeckLinkOutput final : public IOutput {
 public:
  DeckLinkOutput(GpuDevice& gpu, Microsoft::WRL::ComPtr<IDeckLink> device, int deviceIndex, const SdiSpec& spec, const VideoFormat& format);
  ~DeckLinkOutput() override;

  std::string name() const override;      // "DeckLink Duo 2 (1) · 1080i50 · key externo"
  OutputContent content() const override;
  FrameRate rate() const override;
  OutputKind kind() const override { return OutputKind::Sdi; }
  int deviceIndex() const override;
  std::string format() const override;
  OutputColor color() const override;
  bool start() override;
  void stop() override;
  bool present(ID3D11ShaderResourceView* composite, bool waitForClock) override;
  void afterLoss() override;              // larga a placa (pára, desliga o keyer e a saída de vídeo)
  bool lost() const override;
  OutputStats stats() const override;

  std::string problem() const;            // porque é que start() devolveu false, em português

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
