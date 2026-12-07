#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace smartcg {

// Os disparos de fora: OSC (UDP), RossTalk (TCP) e tally TSL UMD 3.1 (UDP), como diz ligacoes.json na pasta de
// trabalho. Tudo começa desligado; cada leitor só se abre se o ficheiro o pedir, e por omissão só em 127.0.0.1.
// Cada disparo vira ações (corpos JSON do POST /api/rundown) que o `Executor` cumpre; devolve o motivo do erro,
// ou vazio se correu bem. Usar só do fio principal do Qt.
class LinksService {
 public:
  using Executor = std::function<std::string(const std::string& actionJson)>;

  LinksService(const std::filesystem::path& workspace, Executor execute);
  ~LinksService();

  void start();   // lê ligacoes.json e abre os leitores que ele pede
  void reload();  // volta a ler: fecha o que estava aberto e abre de novo. Um ficheiro que não se lê deixa tudo como estava

  // GET /api/links: o estado de cada leitor, o que se leu, e os últimos disparos que fizeram alguma coisa.
  std::string statusJson() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
