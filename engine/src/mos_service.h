#pragma once

#include <smartcg/core/project_store.h>
#include <smartcg/core/rundown_desk.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace smartcg {

// O dispositivo MOS: um sistema de redação (NCS) liga-se por TCP e manda os seus alinhamentos, que aparecem como
// alinhamentos do projeto "MOS". Como diz mos.json na pasta de trabalho; começa desligado e só em 127.0.0.1.
// A porta superior (10541) aceita tudo; a inferior (10540) só batimentos e identificação. O que o NCS manda nunca
// vai para o ar. `changed` chama-se depois de cada mensagem que mexeu num alinhamento (para gravar a sessão).
// Usar só do fio principal do Qt.
class MosService {
 public:
  MosService(const std::filesystem::path& workspace, RundownDesk& desk, ProjectStore& store, std::function<void()> changed);
  ~MosService();

  void start();   // lê mos.json e abre as portas, se estiver ligado
  void reload();  // volta a ler; um ficheiro que não se lê deixa tudo como estava

  // GET /api/mos
  std::string statusJson() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
