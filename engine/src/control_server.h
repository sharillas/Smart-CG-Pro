#pragma once

#include <smartcg/core/preset_library.h>
#include <smartcg/render/gpu_device.h>

#include <QString>

#include <filesystem>
#include <memory>

#include "data_service.h"
#include "frame_loop.h"
#include "input_service.h"
#include "links_service.h"
#include "mos_service.h"
#include "outputs_manager.h"
#include "playout_director.h"
#include "rundown_service.h"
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
  void attach(FrameLoop& loop, SceneLibrary& library, PlayoutDirector& director, OutputsManager& outputs, RundownService& rundown,
              PresetLibrary& presets, const std::filesystem::path& workspace, LinksService& links, DataService& data, MosService& mos, InputService& input);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace smartcg
