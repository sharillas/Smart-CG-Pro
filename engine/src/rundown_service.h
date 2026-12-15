#pragma once

#include <smartcg/core/journal.h>
#include <smartcg/core/project_store.h>
#include <smartcg/core/rundown_desk.h>

#include <QElapsedTimer>
#include <QTimer>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

#include "frame_loop.h"
#include "playout_director.h"
#include "scene_library.h"

namespace smartcg {

// O alinhamento dentro do motor: junta a mesa de operação (núcleo) ao playout, aos projetos em disco e ao
// relógio. Acompanha o estado do motor várias vezes por segundo (itens que saíram, saídas automáticas) e
// grava a sessão em estado/sessao.json sempre que muda. Usar só do fio dos pedidos.
class RundownService {
 public:
  RundownService(FrameLoop& loop, SceneLibrary& library, PlayoutDirector& director, const std::filesystem::path& workspace);
  ~RundownService();

  // Abre o alinhamento da sessão gravada. `restored`: as camadas que o motor repôs do diário.
  void start(std::span<const JournalEntry> restored);

  RundownDesk& desk() { return *desk_; }
  ProjectStore& store() { return store_; }
  double now() const;  // segundos desde que o serviço foi criado

  void saveSession();   // grava a sessão se mudou; chamar depois de cada pedido
  void closeSession();  // fecho a pedido: nada fica no ar, mas o alinhamento e a posição ficam para a próxima vez

 private:
  class Port;
  FrameLoop& loop_;
  std::filesystem::path sessionFile_;
  ProjectStore store_;
  std::unique_ptr<Port> port_;
  std::unique_ptr<RundownDesk> desk_;
  QElapsedTimer clock_;
  QTimer timer_;
  std::string savedSession_;
  std::uint64_t savedRevision_ = 0;
};

}  // namespace smartcg
