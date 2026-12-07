#pragma once

#include <smartcg/core/rundown.h>

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace smartcg {

// As cenas em disco, do lado de quem as edita: criar, gravar, mudar o nome, duplicar e apagar.
// Cada cena é uma pasta em cenas\ com um scene.json e, se tiver imagens, uma pasta assets\.
// Tudo lança RundownError: 400 (nome ou id que não serve), 404 (não existe), 422 (a cena tem erros),
// 500 (o disco recusou). Gravar escreve o ficheiro por inteiro ou não escreve nada.
class SceneStore {
 public:
  using Writer = std::function<bool(const std::filesystem::path&, const std::string&)>;

  explicit SceneStore(std::filesystem::path workspace, Writer writer = {});

  // Uma cena vazia com este nome e esta resolução. O id é o nome da pasta, derivado do nome. Devolve o id.
  std::string create(const std::string& name, int width, int height);
  // Grava a cena tal como vem (incluindo o que o motor não usa, como o que o editor guarda para si), depois
  // de confirmar que o motor a consegue ler. O "id" dentro do JSON fica igual ao da pasta.
  void save(const std::string& id, std::string_view sceneJson);
  std::string read(const std::string& id) const;  // o texto de scene.json
  void rename(const std::string& id, const std::string& name);
  std::string duplicate(const std::string& id);  // copia a pasta inteira, com as imagens; devolve o id da cópia
  // Uma cena nova a partir de uma pasta de preset (scene.json e assets\; o preset.json não vai). `name` vazio
  // mantém o nome do preset. Devolve o id. 404 se a pasta não tem scene.json, 400 se o nome não serve, 422 se
  // a cena tem erros; nesses casos não fica nada em cenas\.
  std::string createFromPreset(const std::filesystem::path& presetDir, const std::string& name);
  void remove(const std::string& id);            // move para lixo\: nada é destruído

 private:
  std::filesystem::path dirOf(const std::string& id) const;  // valida o id; 404 se a pasta não existe
  void write(const std::string& id, const std::string& text) const;

  std::filesystem::path root_, trash_;
  Writer writer_;
};

}  // namespace smartcg
