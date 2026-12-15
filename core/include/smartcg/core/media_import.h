#pragma once

#include <smartcg/core/media.h>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace smartcg {

// O nome com que um ficheiro importado fica em media/: o do ficheiro, só com letras, algarismos, '-' e '_'
// (o resto vira '_'). Sem nada aproveitável, "video".
std::string importName(const std::filesystem::path& input);

// Os argumentos do ffmpeg que convertem um vídeo (ProRes, DNxHR, H.264, Animation...) para HAP Alpha em .mov: o formato
// que o motor toca em tempo real, com alfa e sem som (o áudio fica para outra passagem). `ffmpeg` não faz parte da lista.
std::vector<std::string> hapImportArguments(const std::filesystem::path& input, const std::filesystem::path& output);

// Um vídeo já se toca em tempo real tal como está (HAP em .mov, ou imagens)? Falso se for preciso importá-lo.
// Lança MediaError se o ficheiro não existir ou não se conseguir abrir.
bool playsAsIs(const std::filesystem::path& file);

enum class ImportState { Queued, Running, Done, Failed };

struct ImportJob {
  int id = 0;
  std::string scene;
  std::string input;
  ImportState state = ImportState::Queued;
  std::string output;   // relativo à pasta da cena ("media/stinger.mov"), quando acaba
  std::string message;  // porque falhou, ou o que fez
};

// A fila das importações: uma de cada vez, num fio à parte, para nunca atrasar o ar. Quem usa dá o `runner`, que corre o
// ffmpeg com estes argumentos e devolve o código de saída e o que ele escreveu (o motor usa o ffmpeg.exe, os testes um falso).
class MediaImporter {
 public:
  using Runner = std::function<int(const std::vector<std::string>& arguments, std::string& output)>;
  // `available` diz se há ffmpeg para correr; sem ele, submit recusa logo com a razão.
  // `onStop` corre ao destruir, antes de esperar pelo fio: serve para interromper a conversão que estiver a meio.
  MediaImporter(Runner runner, std::function<bool()> available, std::function<void()> onStop = {});
  ~MediaImporter();
  MediaImporter(const MediaImporter&) = delete;
  MediaImporter& operator=(const MediaImporter&) = delete;

  // Põe o ficheiro na fila para ser convertido para <sceneDir>/media/. Devolve o número da tarefa.
  // Lança MediaError se o ficheiro não existir, não tiver extensão de vídeo ou não houver ffmpeg.
  int submit(const std::string& scene, const std::filesystem::path& sceneDir, const std::filesystem::path& input);

  std::vector<ImportJob> jobs() const;  // da mais antiga para a mais recente; ficam as últimas 50

 private:
  void work();

  struct Pending {
    int id;
    std::filesystem::path sceneDir, input;
  };
  Runner runner_;
  std::function<bool()> available_;
  std::function<void()> onStop_;
  mutable std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<Pending> queue_;
  std::vector<ImportJob> jobs_;
  int nextId_ = 1;
  bool stop_ = false;
  std::thread worker_;
};

const char* importStateName(ImportState state);  // "fila", "a converter", "pronto", "falhou"

}  // namespace smartcg
