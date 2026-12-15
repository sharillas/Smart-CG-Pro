#include "output_factory.h"

#include <smartcg/outputs/display_output.h>
#include <smartcg/core/video_format.h>
#include <smartcg/outputs/null_output.h>

#include <algorithm>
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

const SdiDeviceInfo* deviceByIndex(const SdiDevices& devices, int index) {
  for (const SdiDeviceInfo& device : devices.devices)
    if (device.index == index) return &device;
  return nullptr;
}

}  // namespace

std::string parseColorFields(const json& entry, OutputColor& color) {
  if (entry.contains("color")) {
    if (!entry["color"].is_string()) return "\"color\" tem de ser rec709, rec2020, hlg ou pq";
    try {
      color.space = colorSpaceFromName(entry["color"].get<std::string>());
    } catch (const std::invalid_argument&) {
      return "\"color\" tem de ser rec709, rec2020, hlg ou pq";
    }
  }
  if (entry.contains("range")) {
    if (!entry["range"].is_string()) return "\"range\" tem de ser full ou legal";
    try {
      color.range = signalRangeFromName(entry["range"].get<std::string>());
    } catch (const std::invalid_argument&) {
      return "\"range\" tem de ser full ou legal";
    }
  }
  return {};
}

SdiBackend systemSdi() { return {listSdiDevices, openSdiOutput}; }

BuiltOutputs buildOutputs(GpuDevice& gpu, const std::vector<EngineConfig::OutputSpec>& specs, const SdiBackend& sdi) {
  BuiltOutputs built;
  const std::vector<DisplayInfo> displays = listDisplays();
  for (const EngineConfig::OutputSpec& spec : specs) {
    if (spec.null) {
      built.outputs.push_back(std::make_unique<NullOutput>(rateForFps(spec.nullFps)));
      continue;
    }
    if (spec.sdi) {
      std::string problem;
      std::unique_ptr<IOutput> output = sdi.open ? sdi.open(gpu, spec.sdiSpec, problem) : nullptr;
      if (!output) {
        built.problems.push_back(problem.empty() ? "não consegui abrir a placa SDI " + std::to_string(spec.sdiSpec.device) : problem);
        continue;
      }
      built.outputs.push_back(std::move(output));
      continue;
    }
    const DisplayInfo* display = nullptr;
    for (const DisplayInfo& candidate : displays)
      if (candidate.index == spec.display) display = &candidate;
    if (!display) {
      built.problems.push_back("o ecrã " + std::to_string(spec.display) + " não existe");
      continue;
    }
    auto output = std::make_unique<DisplayOutput>(gpu, *display, spec.content, spec.color);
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
    if (!entry.is_object()) continue;
    EngineConfig::OutputSpec spec;
    if (entry.contains("sdi")) {
      // Aqui não se pergunta nada às placas: só se lê. Se a placa já não existir, vê-se ao abrir.
      if (!entry["sdi"].is_number_integer() || !entry.contains("format") || !entry["format"].is_string()) continue;
      spec.sdi = true;
      spec.sdiSpec.device = entry["sdi"].get<int>();
      spec.sdiSpec.format = entry["format"].get<std::string>();
      if (spec.sdiSpec.device < 1 || !findVideoFormat(spec.sdiSpec.format)) continue;
      if (entry.contains("id") && entry["id"].is_number_integer()) spec.sdiSpec.persistentId = entry["id"].get<std::int64_t>();
      if (entry.value("keyer", json("external")) == "internal") spec.sdiSpec.keyer = KeyerMode::Internal;
      spec.sdiSpec.straight = entry.value("alpha", json("premultiplied")) == "straight";
      if (entry.contains("queue") && entry["queue"].is_number_integer())
        spec.sdiSpec.queue = std::clamp(entry["queue"].get<int>(), kMinSdiQueue, kMaxSdiQueue);
      if (!parseColorFields(entry, spec.sdiSpec.color).empty()) spec.sdiSpec.color = {};  // uma cor ilegível não perde a saída
      specs.push_back(spec);
      continue;
    }
    if (!entry.contains("display") || !entry["display"].is_number_integer()) continue;
    spec.display = entry["display"].get<int>();
    try {
      const json content = entry.value("content", json("fill"));
      spec.content = contentFromName(content.is_string() ? content.get<std::string>() : std::string("fill"));
    } catch (const std::exception&) {
      continue;
    }
    if (!parseColorFields(entry, spec.color).empty()) spec.color = {};
    if (spec.display >= 1) specs.push_back(spec);
  }
  return specs;
}

nlohmann::json outputsJson(const std::vector<EngineConfig::OutputSpec>& specs) {
  json outputs = json::array();
  for (const EngineConfig::OutputSpec& spec : specs) {
    if (spec.null) continue;
    if (spec.sdi) {
      json entry = {{"sdi", spec.sdiSpec.device},
                    {"id", spec.sdiSpec.persistentId},
                    {"format", spec.sdiSpec.format},
                    {"keyer", spec.sdiSpec.keyer == KeyerMode::Internal ? "internal" : "external"},
                    {"alpha", spec.sdiSpec.straight ? "straight" : "premultiplied"},
                    {"queue", spec.sdiSpec.queue}};
      // A norma e a gama só se escrevem quando não são as de omissão: um definicoes.json antigo continua igual.
      if (spec.sdiSpec.color.space != ColorSpace::Rec709) entry["color"] = std::string(nameOf(spec.sdiSpec.color.space));
      if (spec.sdiSpec.color.range != SignalRange::Full) entry["range"] = std::string(nameOf(spec.sdiSpec.color.range));
      outputs.push_back(std::move(entry));
    } else {
      json entry = {{"display", spec.display}, {"content", std::string(nameOf(spec.content))}};
      if (spec.color.space != ColorSpace::Rec709) entry["color"] = std::string(nameOf(spec.color.space));
      if (spec.color.range != SignalRange::Full) entry["range"] = std::string(nameOf(spec.color.range));
      outputs.push_back(std::move(entry));
    }
  }
  return outputs;
}

bool saveOutputs(const std::filesystem::path& settingsFile, const std::vector<EngineConfig::OutputSpec>& specs) {
  json root = readSettings(settingsFile);
  root["outputs"] = outputsJson(specs);
  return writeFileAtomically(settingsFile, root.dump(2));
}

std::optional<SdiInputSpec> readSavedInput(const std::filesystem::path& settingsFile) {
  const json root = readSettings(settingsFile);
  const auto found = root.find("input");
  if (found == root.end() || !found->is_object()) return std::nullopt;
  SdiInputSpec spec;
  if (const auto device = found->find("device"); device != found->end() && device->is_number_integer()) spec.device = device->get<int>();
  else return std::nullopt;
  if (const auto id = found->find("id"); id != found->end() && id->is_number_integer()) spec.persistentId = id->get<std::int64_t>();
  return spec;
}

bool saveInput(const std::filesystem::path& settingsFile, const std::optional<SdiInputSpec>& input) {
  json root = readSettings(settingsFile);
  if (input) root["input"] = {{"device", input->device}, {"id", input->persistentId}};
  else root.erase("input");
  return writeFileAtomically(settingsFile, root.dump(2));
}

std::string parseSdiEntry(const json& entry, const SdiDevices& devices, SdiSpec& spec) {
  spec = SdiSpec{};
  if (!entry.is_object() || !entry.contains("sdi") || !entry["sdi"].is_number_integer()) return "\"sdi\" tem de ser o número da placa";
  if (!entry.contains("format") || !entry["format"].is_string()) return "falta \"format\", por exemplo \"1080i50\"";
  const int wanted = entry["sdi"].get<int>();
  spec.format = entry["format"].get<std::string>();
  if (!findVideoFormat(spec.format)) return "o formato \"" + spec.format + "\" não existe";

  if (devices.availability == SdiAvailability::NotBuilt) return "esta compilação não inclui suporte DeckLink";
  if (devices.availability == SdiAvailability::DriverMissing) return "o controlador Desktop Video da Blackmagic não está instalado";

  // A placa: pelo identificador persistente se vier; senão pelo número. Um identificador que já não exista
  // não cai no número: outra placa pode ter ficado com ele, e os grafismos sairiam por outro lado.
  const SdiDeviceInfo* device = nullptr;
  if (entry.contains("id") && entry["id"].is_number_integer() && entry["id"].get<std::int64_t>() != 0) {
    const auto id = entry["id"].get<std::int64_t>();
    for (const SdiDeviceInfo& candidate : devices.devices)
      if (candidate.persistentId == id) device = &candidate;
    if (!device) return "a placa SDI escolhida já não está ligada";
  }
  if (!device) device = deviceByIndex(devices, wanted);
  if (!device) return "a placa SDI " + std::to_string(wanted) + " não existe";
  spec.device = device->index;
  spec.persistentId = device->persistentId;
  const std::string card = "a placa SDI " + std::to_string(device->index);
  if (std::find(device->formats.begin(), device->formats.end(), spec.format) == device->formats.end())
    return card + " não faz " + spec.format + " com keyer";

  if (entry.contains("keyer")) {
    const json& keyer = entry["keyer"];
    if (keyer == "external") spec.keyer = KeyerMode::External;
    else if (keyer == "internal") spec.keyer = KeyerMode::Internal;
    else return "\"keyer\" tem de ser external ou internal";
  }
  if (spec.keyer == KeyerMode::External && !device->externalKey) return card + " não tem keyer externo";
  if (spec.keyer == KeyerMode::Internal && !device->internalKey) return card + " não tem keyer interno";

  if (entry.contains("alpha")) {
    const json& alpha = entry["alpha"];
    if (alpha == "premultiplied") spec.straight = false;
    else if (alpha == "straight") spec.straight = true;
    else return "\"alpha\" tem de ser premultiplied ou straight";
  }
  if (entry.contains("queue")) {
    const json& queue = entry["queue"];
    if (!queue.is_number_integer() || queue.get<int>() < kMinSdiQueue || queue.get<int>() > kMaxSdiQueue)
      return "\"queue\" tem de estar entre " + std::to_string(kMinSdiQueue) + " e " + std::to_string(kMaxSdiQueue);
    spec.queue = queue.get<int>();
  }
  return parseColorFields(entry, spec.color);
}

std::string sdiDevicesJson(const SdiDevices& devices) {
  nlohmann::ordered_json list = nlohmann::ordered_json::array();
  for (const SdiDeviceInfo& device : devices.devices)
    list.push_back({{"index", device.index},
                    {"name", device.name},
                    {"model", device.model},
                    {"id", device.persistentId},
                    {"keyer", {{"external", device.externalKey}, {"internal", device.internalKey}}},
                    {"reference", device.referenceInput},
                    {"formats", device.formats}});
  const char* reason = devices.availability == SdiAvailability::Ok ? "" : devices.availability == SdiAvailability::NotBuilt ? "not-built" : "driver-missing";
  const nlohmann::ordered_json root = {{"available", devices.availability == SdiAvailability::Ok}, {"reason", reason}, {"devices", std::move(list)}};
  return root.dump(-1, ' ', false, json::error_handler_t::replace);
}

}  // namespace smartcg
