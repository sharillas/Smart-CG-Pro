#pragma once

#include <smartcg/render/gpu_device.h>

#include <QString>

#include <filesystem>
#include <memory>

#include "frame_loop.h"
#include "output_factory.h"
#include "playout_director.h"
#include "scene_library.h"

namespace smartcg {

// A API do motor: REST numa porta e WebSocket na seguinte, só em 127.0.0.1. Ver docs/API.md.
class ControlServer {
 public:
  ControlServer();
  ~ControlServer();

  // Ocupa as duas portas. false (com o motivo) se alguma já estiver em uso.
  bool listen(int port, QString* error);

  // Liga os pedidos ao motor. Chamar uma vez, depois de listen.
  // `applied` são as saídas com que o motor arrancou; `sdi` é de onde vêm as placas (nos testes, simuladas).
  void attach(GpuDevice& gpu, FrameLoop& loop, SceneLibrary& library, PlayoutDirector& director, const std::filesystem::path& workspace,
              std::vector<EngineConfig::OutputSpec> applied = {}, SdiBackend sdi = systemSdi());

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
