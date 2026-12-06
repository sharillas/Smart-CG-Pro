#pragma once

#include <smartcg/core/scene.h>

#include <cstddef>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

// Um pedido sobre alinhamentos ou projetos que não se pode cumprir. `status` é o código HTTP que lhe corresponde
// e a mensagem é para o operador ler.
class RundownError : public std::runtime_error {
 public:
  RundownError(int status, const std::string& message) : std::runtime_error(message), status_(status) {}
  int status() const { return status_; }

 private:
  int status_;
};

// Um item do alinhamento: uma cena com os valores dos campos, pronta a ir para o ar.
struct RundownItem {
  std::string id{};     // "i1", "i2"… dado pelo alinhamento; nunca muda
  std::string scene{};  // id da cena
  std::string name{};   // opcional; sem nome mostra-se o primeiro campo preenchido
  int layer = 10;       // 1 = atrás
  FieldValues fields{};
  std::string key{};    // "" ou "F1"…"F12": a tecla que põe e tira este item
  double duration = 0;  // segundos no ar; 0 = fica até ser tirado
};

struct Rundown {
  std::string name{};
  int next = 1;  // o número do próximo id
  std::vector<RundownItem> items{};
};

inline constexpr std::size_t kMaxRundownItems = 2000;
inline constexpr std::size_t kMaxNameBytes = 120;
inline constexpr std::size_t kMaxItemFields = 64;
inline constexpr std::size_t kMaxFieldBytes = 2000;
inline constexpr double kMaxDuration = 86400;

std::string rundownJson(const Rundown& rundown);
// Lê um alinhamento gravado. Lança RundownError (422) se o texto não for um alinhamento; os itens que não se
// percebem (ou com id repetido) saltam-se, e os valores fora dos limites são trazidos para dentro deles.
Rundown parseRundown(std::string_view json, int maxLayers = 20);

// O que muda num item; o que não vier fica como está. Os campos juntam-se aos que o item já tem.
struct ItemEdit {
  std::optional<std::string> name{};
  std::optional<int> layer{};
  std::optional<FieldValues> fields{};
  std::optional<std::string> key{};
  std::optional<double> duration{};
};

// Todas lançam RundownError: 404 se o item não existe, 400 se um valor não serve, 409 se o alinhamento está cheio.
// Uma tecla só serve um item: dá-la a um tira-a de quem a tinha.
const RundownItem* findItem(const Rundown& rundown, std::string_view id);
int indexOf(const Rundown& rundown, std::string_view id);  // -1 se não existe
// Acrescenta a seguir a `afterId` (vazio, ou um id que não exista: no fim). O id de `item` é ignorado; devolve o novo.
std::string addItem(Rundown& rundown, RundownItem item, std::string_view afterId, int maxLayers);
void editItem(Rundown& rundown, std::string_view id, const ItemEdit& edit, int maxLayers);
RundownItem removeItem(Rundown& rundown, std::string_view id);
void moveItem(Rundown& rundown, std::string_view id, int toIndex);  // o índice é trazido para dentro da lista
std::string duplicateItem(Rundown& rundown, std::string_view id);   // a cópia fica na linha seguinte, sem tecla
// Repõe um item removido, com o id que tinha, na posição `index`. 409 se o id já estiver em uso.
void insertItem(Rundown& rundown, RundownItem item, int index);

bool validKey(std::string_view key);  // "" ou F1…F12
bool validId(std::string_view id);    // 1 a 48 letras minúsculas, algarismos e hífenes; serve para nomes de pastas
// Um nome de pasta seguro a partir de um nome qualquer: minúsculas sem acentos, hífenes, no máximo 40 caracteres.
std::string slugFor(std::string_view name);
// O que se mostra na linha do alinhamento: o nome; sem ele, o primeiro campo preenchido pela ordem dada
// (e depois por ordem alfabética dos ids); sem nenhum, o id da cena.
std::string itemTitle(const RundownItem& item, std::span<const std::string> fieldOrder);

}  // namespace smartcg
