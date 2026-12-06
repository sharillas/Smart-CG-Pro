#pragma once

#include <smartcg/core/scene.h>

#include <string>
#include <string_view>

namespace smartcg {

// Limites do formato.
inline constexpr int kMinSceneSide = 16, kMaxSceneSide = 16384, kMaxLayers = 20;

// Lê uma cena no formato "smartcg.scene" versão 1. Lança SceneError com o caminho do problema.
Scene parseScene(std::string_view json);

std::string serializeScene(const Scene& scene);

// Um id serve de nome de pasta: não vazio, sem / \ : nem "..".
bool isValidSceneId(std::string_view id);

}  // namespace smartcg
