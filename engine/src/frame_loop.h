#pragma once

#include <smartcg/core/commands.h>
#include <smartcg/core/protocol.h>
#include <smartcg/outputs/output.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace smartcg {

// O ciclo de frames: um fio próprio que executa os comandos, desenha as camadas e entrega cada frame às saídas.
// Não abre ficheiros nem desenha texto: cada comando traz os recursos da camada já prontos (ver PlayoutDirector).
// A antevisão é um grafismo à parte, sempre em permanência, que nunca é entregue às saídas; o Programa e a
// Antevisão seguem, reduzidos, para uma zona de memória que o Studio lê (status().monitorsName).
// A primeira saída que não esteja perdida marca o ritmo; sem nenhuma, usa-se um relógio interno a 50 fps.
class FrameLoop {
 public:
  FrameLoop(GpuDevice& gpu, int width, int height);
  ~FrameLoop();
  FrameLoop(const FrameLoop&) = delete;
  FrameLoop& operator=(const FrameLoop&) = delete;

  // Troca as saídas entre dois frames. As saídas chegam já abertas (start); as antigas são fechadas aqui.
  void setOutputs(std::vector<std::unique_ptr<IOutput>> outputs);

  // O mesmo, ficando com as saídas atuais que `keep` aceitar: essas não são fechadas nem perdem frames, e ficam
  // primeiro, pela ordem em que estavam; `added` vêm a seguir. `keep` corre no fio de render, entre dois frames.
  void setOutputs(std::vector<std::unique_ptr<IOutput>> added, std::function<bool(const IOutput&)> keep);

  // Saídas pedidas que não abriram, e porquê: ficam no estado até serem trocadas por outra lista.
  void setOutputProblems(std::vector<std::string> problems);

  bool submit(Command c);  // de qualquer fio; false se a fila estiver cheia

  void start();  // só volta depois de os comandos já submetidos estarem aplicados e no estado (no máximo 2 s)
  void stop();

  // De qualquer fio:
  EngineStatus status() const;
  std::string journal() const;                       // o diário do que está no ar; vazio antes do primeiro frame
  std::uint64_t stateVersion() const;                // sobe quando as camadas ou as saídas mudam
  std::vector<std::uint8_t> programPng(int width);   // o programa sobre xadrez; espera pelo frame seguinte; vazio se falhar
  std::vector<std::uint8_t> previewPng(int width);   // o mesmo, com o grafismo da antevisão (Command::Type::Preview)
  bool deviceLost() const;
  std::uint64_t framesDelivered() const;             // total de frames feitos; se parar de subir, o render parou

 private:
  std::vector<std::uint8_t> png(bool ofPreview, int width);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
