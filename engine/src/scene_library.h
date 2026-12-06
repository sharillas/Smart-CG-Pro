#pragma once

#include <smartcg/core/scene.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace smartcg {

// As cenas da pasta de trabalho: uma pasta por cena, com um scene.json. O nome da pasta é o id.
// Pode ser usada de vários fios.
class SceneLibrary {
 public:
  explicit SceneLibrary(std::filesystem::path scenesDir);

  std::vector<std::string> ids() const;  // por ordem alfabética; só pastas com scene.json

  // A cena, lida do disco se o ficheiro mudou desde a última vez. nullptr se não existir.
  // Lança SceneError se o ficheiro tiver erros.
  std::shared_ptr<const Scene> load(const std::string& id);

  std::filesystem::path dirOf(const std::string& id) const;

  // Confirma que todas as imagens da cena existem e abrem. Lança ImageError.
  void checkImages(const Scene& scene) const;

 private:
  struct Entry {
    std::filesystem::file_time_type time;
    std::uintmax_t size = 0;
    std::shared_ptr<const Scene> scene;
  };
  std::filesystem::path dir_;
  std::mutex mutex_;
  std::map<std::string, Entry> cache_;
};

}  // namespace smartcg
