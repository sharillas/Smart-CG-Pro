#pragma once

#include <smartcg/core/data.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace smartcg {

// As fontes de dados do motor: lê fontes.json da pasta de trabalho e mantém as tabelas do DataStore em dia. Os
// ficheiros leem-se quando mudam e os endereços http(s) em segundo plano, com tempo limite, sem nunca esperar
// pela rede no fio dos pedidos. Uma fonte que falha guarda o último valor bom. Usar só do fio principal do Qt.
class DataService {
 public:
  explicit DataService(const std::filesystem::path& workspace);
  ~DataService();

  const DataStore& store() const;

  // Quando os valores mudam, no fio principal. Só se avisa das mudanças a partir da chamada.
  void setOnChange(std::function<void()> callback);

  void start();   // lê fontes.json, lê já os ficheiros, lança os pedidos e põe o relógio a andar
  void reload();  // volta a ler fontes.json: as fontes novas ou alteradas recomeçam, as que saíram apagam-se
  // Lê já uma fonte (ou todas, se `source` for vazio). false se a fonte não existe.
  bool refresh(const std::string& source);

  // GET /api/data. Com `withValues`, cada fonte traz os seus valores (até 500).
  std::string statusJson(bool withValues) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
