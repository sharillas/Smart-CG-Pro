#include "output_factory.h"

#include <nlohmann/json.hpp>
#include <smartcg/outputs/display_output.h>
#include <smartcg/outputs/null_output.h>

#include <cmath>
#include <fstream>
#include <sstream>

#include "journal_writer.h"

namespace smartcg {
namespace {

using json = nlohmann::json;

json readSettings(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return json::object();
  std::ostringstream text;
  text << in.rdbuf();
  json root = json::parse(text.str(), nullptr, /*allow_exceptions=*/false);
  return root.is_object() ? root : json::object();
}

FrameRate rateForFps(double fps) {
  // Cadências de vídeo fracionárias exatas; o resto em milésimos.
  if (std::abs(fps - 59.94) < 0.01) return kRate5994;
  if (std::abs(fps - 29.97) < 0.01) return kRate2997;
  if (std::abs(fps - 23.976) < 0.01) return {24000, 1001};
  return {static_cast<int>(std::lround(fps * 1000)), 1000};
}

}  // namespace

BuiltOutputs buildOutputs(GpuDevice& gpu, const std::vector<EngineConfig::OutputSpec>& specs) {
  BuiltOutputs built;
  const std::vector<DisplayInfo> displays = listDisplays();
  for (const EngineConfig::OutputSpec& spec : specs) {
    if (spec.null) {
      built.outputs.push_back(std::make_unique<NullOutput>(rateForFps(spec.nullFps)));
      continue;
    }
    const DisplayInfo* display = nullptr;
    for (const DisplayInfo& candidate : displays)
      if (candidate.index == spec.display) display = &candidate;
    if (!display) {
      built.problems.push_back("o ecrã " + std::to_string(spec.display) + " não existe");
      continue;
    }
    auto output = std::make_unique<DisplayOutput>(gpu, *display, spec.content);
    if (!output->start()) {
      built.problems.push_back("não consegui abrir a saída no ecrã " + std::to_string(spec.display));
      continue;
    }
    built.outputs.push_back(std::move(output));
  }
  return built;
}

std::vector<EngineConfig::OutputSpec> readSavedOutputs(const std::filesystem::path& settingsFile) {
  std::vector<EngineConfig::OutputSpec> specs;
  const json root = readSettings(settingsFile);
  const auto outputs = root.find("outputs");
  if (outputs == root.end() || !outputs->is_array()) return specs;
  for (const json& entry : *outputs) {
    if (!entry.is_object() || !entry.contains("display") || !entry["display"].is_number_integer()) continue;
    EngineConfig::OutputSpec spec;
    spec.display = entry["display"].get<int>();
    try {
      spec.content = contentFromName(entry.value("content", std::string("fill")));
    } catch (const std::exception&) {
      continue;
    }
    if (spec.display >= 1) specs.push_back(spec);
  }
  return specs;
}

bool saveOutputs(const std::filesystem::path& settingsFile, const std::vector<EngineConfig::OutputSpec>& specs) {
  json root = readSettings(settingsFile);
  json outputs = json::array();
  for (const EngineConfig::OutputSpec& spec : specs)
    if (!spec.null) outputs.push_back({{"display", spec.display}, {"content", std::string(nameOf(spec.content))}});
  root["outputs"] = std::move(outputs);
  return writeFileAtomically(settingsFile, root.dump(2));
}

}  // namespace smartcg
