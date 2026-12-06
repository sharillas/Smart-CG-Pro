#pragma once

#include <smartcg/outputs/output.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "engine_config.h"

namespace smartcg {

// Abre as saídas pedidas. Uma saída que não se consiga abrir (ecrã que já não existe, por exemplo)
// fica de fora e o motivo vai para `problems`.
struct BuiltOutputs {
  std::vector<std::unique_ptr<IOutput>> outputs;
  std::vector<std::string> problems;
};
BuiltOutputs buildOutputs(GpuDevice& gpu, const std::vector<EngineConfig::OutputSpec>& specs);

// As saídas gravadas em definicoes.json: {"outputs":[{"display":1,"content":"fill"}]}. Vazio se não houver.
std::vector<EngineConfig::OutputSpec> readSavedOutputs(const std::filesystem::path& settingsFile);

// Grava as saídas de ecrã em definicoes.json, sem mexer no resto do ficheiro.
bool saveOutputs(const std::filesystem::path& settingsFile, const std::vector<EngineConfig::OutputSpec>& specs);

}  // namespace smartcg
