#pragma once

// As ligações: que leitores de rede estão ligados (OSC, RossTalk, tally) e o que cada disparo faz.
// Vêm de ligacoes.json na pasta de trabalho. Uma ação é o corpo JSON de um pedido a POST /api/rundown
// (ver docs/API.md), por isso tem os mesmos erros e a mesma gravação da sessão que um botão do Studio.

#include <smartcg/core/osc.h>
#include <smartcg/core/tsl.h>

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

inline constexpr std::size_t kMaxBindings = 500;
inline constexpr std::size_t kMaxActionsPerBinding = 16;

struct ListenerConfig {
  bool enabled = false;
  int port = 0;
  std::string bind = "127.0.0.1";  // só se escuta noutra interface se o operador o pedir
};

struct Binding {
  enum class Kind { Osc, RossTalk, Tally } kind = Kind::Osc;
  std::string match{};  // OSC: o endereço; RossTalk: a forma canónica ("GPI 1")
  int source = 0;       // tally: o endereço do ecrã TSL
  int lamp = 1;         // tally: 1 a 4
  bool on = true;       // tally: dispara ao acender (true) ou ao apagar (false)
  std::vector<std::string> actions{};  // corpos JSON, por ordem
};

struct LinksConfig {
  ListenerConfig osc{false, 5702, "127.0.0.1"};
  ListenerConfig rosstalk{false, 7788, "127.0.0.1"};
  ListenerConfig tally{false, 4003, "127.0.0.1"};
  std::vector<Binding> bindings{};
  std::vector<std::string> problems{};  // o que se saltou, e porquê, para o operador ler
};

// Lê ligacoes.json. Lança std::invalid_argument se não for um objeto JSON; o resto lê-se com tolerância:
// um leitor com porta ou endereço que não servem fica desligado e uma ligação mal feita salta-se, e cada um
// fica em `problems`.
LinksConfig parseLinks(std::string_view json);

// As ações (corpos JSON) que um disparo provoca: primeiro as ligações do operador, por ordem, e no OSC depois
// as embutidas em /smartcg/… . Soltar um botão OSC (argumento 0 ou falso) não dispara nada.
std::vector<std::string> actionsForOsc(const LinksConfig& config, const OscMessage& message);
std::vector<std::string> actionsForRossTalk(const LinksConfig& config, const std::string& canonical);
std::vector<std::string> actionsForTally(const LinksConfig& config, const TallyEvent& event);

}  // namespace smartcg
