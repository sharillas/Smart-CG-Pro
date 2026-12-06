#pragma once

// Ajudas partilhadas pelos testes. A macro EXEMPLOS_DIR vem do CMake.

#include <smartcg/core/scene.h>
#include <smartcg/core/scene_json.h>

#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

inline std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) throw std::runtime_error("não consigo ler " + path);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

// A cena de exemplo, lida uma vez.
inline std::shared_ptr<const smartcg::Scene> exampleScene() {
  static const auto scene = std::make_shared<const smartcg::Scene>(
      smartcg::parseScene(readFile(EXEMPLOS_DIR "/cenas/oraculo-de-exemplo/scene.json")));
  return scene;
}

// Uma cena mínima válida com `fragment` acrescentado ao objeto de topo.
inline std::string sceneWith(const std::string& fragment) {
  return R"({"format":"smartcg.scene","version":1,"id":"teste","name":"Teste",)" + fragment + "}";
}

// Uma cena mínima válida com estes nós.
inline std::string sceneWithNodes(const std::string& nodes) { return sceneWith("\"nodes\":[" + nodes + "]"); }
