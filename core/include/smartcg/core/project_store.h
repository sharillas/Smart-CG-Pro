#pragma once

#include <smartcg/core/rundown.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace smartcg {

struct RundownInfo {
  std::string id{}, name{};
  int items = 0;
  std::string error{};  // porque não se consegue ler; vazio se está bom
};

struct ProjectInfo {
  std::string id{}, name{};
  std::vector<RundownInfo> rundowns{};
};

// Os projetos e os alinhamentos em disco, dentro da pasta de trabalho:
//   projetos/<projeto>/projeto.json
//   projetos/<projeto>/alinhamentos/<alinhamento>.json
//   lixo/                               o que foi apagado (nada se destrói)
// Os ids são os nomes das pastas e dos ficheiros: derivam do nome dado e não mudam quando o nome muda.
// Todas as operações lançam RundownError: 400 (nome ou id que não serve), 404 (não existe), 422 (ficheiro
// estragado), 500 (o disco recusou).
class ProjectStore {
 public:
  // Escreve um ficheiro por inteiro ou não escreve nada; false se falhar.
  using Writer = std::function<bool(const std::filesystem::path&, const std::string&)>;

  explicit ProjectStore(std::filesystem::path workspace, Writer writer = {});

  std::vector<ProjectInfo> list() const;  // por nome; os alinhamentos de cada um também

  std::string createProject(const std::string& name);  // já com um alinhamento vazio, "Alinhamento"; devolve o id
  void renameProject(const std::string& project, const std::string& name);
  void deleteProject(const std::string& project);

  std::string createRundown(const std::string& project, const std::string& name);
  void renameRundown(const std::string& project, const std::string& rundown, const std::string& name);
  std::string duplicateRundown(const std::string& project, const std::string& rundown);
  void deleteRundown(const std::string& project, const std::string& rundown);

  bool exists(const std::string& project, const std::string& rundown) const;
  Rundown load(const std::string& project, const std::string& rundown) const;
  void save(const std::string& project, const std::string& rundown, const Rundown& content);

 private:
  std::filesystem::path projectDir(const std::string& project) const;                       // valida o id; 404 se não existe
  std::filesystem::path rundownFile(const std::string& project, const std::string& rundown) const;
  void write(const std::filesystem::path& file, const std::string& content) const;
  void toTrash(const std::filesystem::path& what, const std::string& label) const;

  std::filesystem::path root_, trash_;
  Writer writer_;
};

}  // namespace smartcg
