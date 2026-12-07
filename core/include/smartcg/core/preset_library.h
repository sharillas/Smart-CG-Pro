#pragma once

#include <smartcg/core/rundown.h>

#include <filesystem>
#include <string>
#include <vector>

namespace smartcg {

// Um preset: uma cena já desenhada, pronta a servir de ponto de partida.
struct PresetInfo {
  std::string id;           // "biblioteca/<pasta>" ou "meus/<pasta>"
  std::string name;         // o nome da cena
  std::string category;     // "Oráculos", "Marcadores"…
  std::string description;  // uma frase, para quem escolhe
  int width = 0, height = 0;
  bool user = false;        // true se vem da pasta presets\ do utilizador
};

// Os presets disponíveis: a biblioteca que se instala com o programa e a pasta presets\ da pasta de trabalho.
// Cada preset é uma pasta com um scene.json (o mesmo formato das cenas) e, se tiver imagens, uma pasta assets\.
// Um preset.json ao lado, opcional, diz a categoria, a descrição e a ordem dentro da categoria:
//   { "category": "Oráculos", "description": "Uma barra com o nome e o cargo.", "order": 10 }
// Pastas que não sejam presets (sem scene.json, ou com uma cena que o motor não lê) ficam de fora.
// Os métodos que dão a pasta ou o texto de um preset lançam RundownError: 400 (id que não serve), 404 (não existe).
class PresetLibrary {
 public:
  PresetLibrary(std::filesystem::path builtinDir, std::filesystem::path userDir);

  // Por categoria (por ordem alfabética), depois pela ordem do preset e pelo nome; os do utilizador no fim.
  std::vector<PresetInfo> list() const;
  std::filesystem::path dirOf(const std::string& id) const;
  std::string read(const std::string& id) const;  // o texto do scene.json do preset

 private:
  std::filesystem::path builtin_, user_;
};

}  // namespace smartcg
