#pragma once

// Fontes de dados: CSV e JSON reduzidos a uma tabela plana de caminho → texto, e os modelos {{fonte.caminho}}
// que os campos dos itens usam para os ler. Nada aqui toca na rede nem no disco: quem lê (o motor) entrega o
// texto, e este código só o percebe.

#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

inline constexpr std::size_t kMaxSourceBytes = 2 * 1024 * 1024;
inline constexpr std::size_t kMaxDataPaths = 10000;  // valores guardados por fonte
inline constexpr std::size_t kMaxSources = 50;
inline constexpr int kMaxJsonDepth = 32;

using DataTable = std::map<std::string, std::string>;

// O conteúdo de uma fonte não se percebe.
class DataError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// CSV: a primeira linha dá os nomes das colunas. Cria "[n].coluna" para cada linha n (a contar de 1), "coluna"
// para a primeira linha de dados e "#" com o número de linhas. Separador (vírgula, ponto e vírgula ou
// tabulação) deduzido do cabeçalho; aspas à RFC 4180; BOM tirado; texto que não é UTF-8 lê-se como Windows-1252.
DataTable parseCsv(std::string_view text);

// JSON: objetos juntam-se com ".", listas com "[n]" (a partir de 1) e "lista.#" tem o tamanho. A raiz é um objeto
// ou uma lista; números e booleanos viram texto, null fica vazio.
DataTable parseJsonData(std::string_view text);

struct SourceSpec {
  enum class Kind { File, Url } kind = Kind::File;
  std::string id{};        // como validId (minúsculas, algarismos, hífenes)
  std::string location{};  // caminho do ficheiro ou endereço http(s)
  std::string format{};    // "csv", "json" ou "auto" (decide-se pelo conteúdo)
  int interval = 2;        // segundos entre leituras, de 1 a 3600
};

struct SourcesConfig {
  std::vector<SourceSpec> sources{};
  std::vector<std::string> problems{};  // o que se saltou, e porquê
};

// Lê fontes.json. Lança std::invalid_argument se não for um objeto JSON; as fontes mal feitas saltam-se.
SourcesConfig parseSources(std::string_view json);

// As fontes em memória e a expansão dos modelos. Usar sempre do mesmo fio.
class DataStore {
 public:
  struct Status {
    std::string id{};
    bool ok = false;
    std::string error{};
    int entries = 0;
  };

  // Guarda a tabela de uma fonte (e apaga o erro). A revisão só sobe se os valores mudaram.
  void setTable(const std::string& id, DataTable table);
  // A fonte falhou: fica o último valor bom, e o motivo. Não mexe na revisão.
  void setError(const std::string& id, const std::string& error);
  void remove(const std::string& id);

  // Troca cada {{fonte.caminho}} pelo valor. O que não existe dá texto vazio e vai para `missing`. O valor
  // trocado não se volta a expandir. Chavetas soltas ficam como estão.
  std::string expand(std::string_view text, std::vector<std::string>* missing = nullptr) const;
  static bool hasTemplate(std::string_view text);

  // Os valores de uma fonte (com o último valor bom, mesmo que agora falhe); nulo se a fonte não existe.
  const DataTable* table(const std::string& id) const;

  std::uint64_t revision() const { return revision_; }
  std::vector<Status> status() const;  // por ordem de id

 private:
  struct Entry {
    DataTable table{};
    std::string error{};
  };
  std::map<std::string, Entry> sources_{};
  std::uint64_t revision_ = 1;
};

}  // namespace smartcg
