#include "input_service.h"

#include <nlohmann/json.hpp>

#include "log.h"
#include "output_factory.h"

namespace smartcg {
namespace {

using ordered_json = nlohmann::ordered_json;

const char* availabilityText(SdiAvailability availability) {
  return availability == SdiAvailability::Ok ? "ok" : availability == SdiAvailability::NotBuilt ? "not-built" : "driver-missing";
}

}  // namespace

InputBackend systemInput() { return {listSdiInputs, openSdiInput}; }

InputService::InputService(FrameLoop& loop, std::filesystem::path settingsFile, InputBackend backend)
    : loop_(loop), settingsFile_(std::move(settingsFile)), backend_(std::move(backend)) {}

std::string InputService::open(const SdiInputSpec& spec, SdiInputSpec& found) {
  if (!backend_.list || !backend_.open) return "esta compilação não tem entradas SDI";
  const SdiInputs inputs = backend_.list();
  if (inputs.availability == SdiAvailability::NotBuilt) return "esta compilação não inclui suporte DeckLink";
  if (inputs.availability == SdiAvailability::DriverMissing) return "o controlador Desktop Video da Blackmagic não está instalado";
  // Como nas saídas: com identificador, é essa placa ou nenhuma; nunca outra com o mesmo número.
  const SdiInputInfo* device = nullptr;
  if (spec.persistentId != 0) {
    for (const SdiInputInfo& candidate : inputs.devices)
      if (candidate.persistentId == spec.persistentId) device = &candidate;
    if (!device) return "a entrada escolhida já não está ligada";
  } else {
    for (const SdiInputInfo& candidate : inputs.devices)
      if (candidate.index == spec.device) device = &candidate;
    if (!device) return "a entrada " + std::to_string(spec.device) + " não existe";
  }
  found.device = device->index;
  found.persistentId = device->persistentId;
  std::string problem;
  std::unique_ptr<ISdiInput> input = backend_.open(found, problem);
  if (!input) return problem.empty() ? "a entrada não abriu" : problem;
  loop_.setInput(std::move(input));
  return {};
}

void InputService::start() {
  requested_ = readSavedInput(settingsFile_);
  if (!requested_) return;
  SdiInputSpec found;
  problem_ = open(*requested_, found);
  if (problem_.empty()) logLine("entrada SDI aberta: " + loop_.inputInfo().name);
  else logLine("a entrada SDI gravada não abriu: " + problem_);
}

InputService::Result InputService::apply(const std::string& body) {
  using json = nlohmann::json;
  json request = json::parse(body, nullptr, /*allow_exceptions=*/false);
  if (!request.is_object() || !request.contains("input")) return {400, "o pedido tem de ser {\"input\":{\"device\":1}} ou {\"input\":null}"};
  const json& wanted = request["input"];
  if (wanted.is_null()) {
    loop_.setInput(nullptr);
    requested_.reset();
    problem_.clear();
    if (!saveInput(settingsFile_, std::nullopt)) logLine("não consegui gravar a entrada em definicoes.json");
    return {};
  }
  if (!wanted.is_object() || !wanted.contains("device") || !wanted["device"].is_number_integer()) return {400, "\"input\" tem de trazer o número da placa em \"device\""};
  SdiInputSpec spec;
  spec.device = wanted["device"].get<int>();
  if (wanted.contains("id")) {
    if (!wanted["id"].is_number_integer()) return {400, "\"id\" tem de ser o identificador da placa"};
    spec.persistentId = wanted["id"].get<std::int64_t>();
  }
  SdiInputSpec found;
  const std::string problem = open(spec, found);
  if (!problem.empty()) return {422, problem};
  requested_ = found;
  problem_.clear();
  if (!saveInput(settingsFile_, requested_)) logLine("não consegui gravar a entrada em definicoes.json");
  logLine("entrada SDI aberta: " + loop_.inputInfo().name);
  return {};
}

std::string InputService::json() const {
  ordered_json root;
  const FrameLoop::InputInfo info = loop_.inputInfo();
  root["open"] = info.open;
  root["name"] = info.name;
  root["signal"] = info.status.signal;
  root["format"] = info.status.format;
  root["frames"] = info.status.frames;
  root["problem"] = problem_;
  if (requested_) root["requested"] = {{"device", requested_->device}, {"id", requested_->persistentId}};
  else root["requested"] = nullptr;
  ordered_json devices = ordered_json::array();
  std::string availability = "not-built";
  if (backend_.list) {
    const SdiInputs inputs = backend_.list();
    availability = availabilityText(inputs.availability);
    for (const SdiInputInfo& device : inputs.devices)
      devices.push_back({{"device", device.index}, {"name", device.name}, {"model", device.model}, {"id", device.persistentId}});
  }
  root["availability"] = availability;
  root["devices"] = std::move(devices);
  return root.dump(-1, ' ', false, ordered_json::error_handler_t::replace);
}

}  // namespace smartcg
