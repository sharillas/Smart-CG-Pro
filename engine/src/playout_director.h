#pragma once

#include <smartcg/core/playout_shadow.h>
#include <smartcg/render/layer_preparer.h>

#include <string>

#include "frame_loop.h"
#include "scene_library.h"

namespace smartcg {

// O resultado de um pedido de playout, já com o código HTTP que lhe corresponde.
struct PlayoutResult {
  int status = 200;   // 200, 404 (a cena não existe), 422 (não se consegue preparar), 503 (fila cheia)
  std::string error;  // vazio se correu bem
  int layer = 0;
};

// Recebe os pedidos de playout e entrega-os ao ciclo de frames com tudo pronto: lê a cena, abre as imagens
// e desenha os textos aqui, no fio de controlo, para o fio de render só ter de trocar ponteiros.
// Um pedido que não se consiga preparar é recusado e o que está no ar não muda.
// Usar sempre do mesmo fio (o dos pedidos): a ordem das chamadas é a ordem dos comandos.
class PlayoutDirector {
 public:
  PlayoutDirector(GpuDevice& gpu, SceneLibrary& library, FrameLoop& loop);

  PlayoutResult play(const std::string& sceneId, int layer, const FieldValues& fields);     // layer 0: a camada da cena
  PlayoutResult update(int layer, const FieldValues& fields);                               // junta aos campos que a camada tem
  PlayoutResult stop(int layer);
  PlayoutResult clearAll();
  PlayoutResult restore(int layer, const std::string& sceneId, const FieldValues& fields);  // direto para permanência
  // O grafismo da antevisão: parado em permanência, sem tocar no programa nem nas saídas. Cena vazia: antevisão vazia.
  PlayoutResult preview(const std::string& sceneId, const FieldValues& fields);

 private:
  PlayoutResult put(Command::Type type, const std::string& sceneId, int layer, const FieldValues& fields);

  SceneLibrary& library_;
  FrameLoop& loop_;
  LayerPreparer preparer_;
  std::shared_ptr<const PreparedLayer> preview_;  // o que está na antevisão: as texturas que não mudarem aproveitam-se
  PlayoutShadow shadow_;  // o que foi pedido para cada camada: é com isto que um update sabe que texto desenhar
};

}  // namespace smartcg
