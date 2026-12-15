#pragma once

#include <smartcg/outputs/output.h>

#include <memory>
#include <string>
#include <vector>

namespace smartcg {

struct DisplayInfo {
  int index;          // a partir de 1
  std::wstring name;  // nome do dispositivo no Windows, por exemplo \\.\DISPLAY2
  int x, y, width, height;
  double refreshHz;
  bool primary;
};

// Os ecrãs ligados, ordenados pelo nome do dispositivo.
std::vector<DisplayInfo> listDisplays();

// Pede ao Windows medidas em píxeis reais, sem escala. Chamar uma vez, no arranque do processo.
void enableDpiAwareness();

// A cadência de vídeo de um ecrã: 59 Hz é 59,94; um valor desconhecido conta como 60.
FrameRate rateForRefresh(double refreshHz);

// Saída pela placa gráfica.
// Num ecrã que não é o principal: janela sem moldura a cobri-lo todo, por cima, com o cursor escondido.
// No ecrã principal: janela normal de 960×540, para nunca tapar o ecrã do operador.
// A saída perde-se se a janela for fechada, se o ecrã desaparecer ou mudar, ou se a gráfica falhar.
class DisplayOutput : public IOutput {
 public:
  DisplayOutput(GpuDevice& gpu, const DisplayInfo& display, OutputContent content, OutputColor color = {});
  ~DisplayOutput() override;

  std::string name() const override;
  OutputContent content() const override;
  OutputColor color() const override;
  FrameRate rate() const override;
  OutputKind kind() const override { return OutputKind::Display; }
  int displayIndex() const override;
  bool start() override;
  void stop() override;
  bool present(ID3D11ShaderResourceView* composite, bool waitForClock) override;
  bool lost() const override;
  OutputStats stats() const override;

  HWND window() const;  // nullptr se a janela não existir
  // Frames em que o passo foi marcado pelo relógio do sistema, por o ecrã não o marcar (janela tapada ou minimizada).
  std::uint64_t timerPacedFrames() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
