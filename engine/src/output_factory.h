#pragma once

#include <nlohmann/json.hpp>
#include <smartcg/outputs/output.h>
#include <smartcg/outputs/sdi.h>
#include <smartcg/outputs/sdi_input.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine_config.h"

namespace smartcg {

// De onde vêm as placas SDI. A sério é o controlador das placas; nos testes é um simulado.
struct SdiBackend {
  std::function<SdiDevices()> list;
  std::function<std::unique_ptr<IOutput>(GpuDevice&, const SdiSpec&, std::string&)> open;
};
SdiBackend systemSdi();

// Abre as saídas pedidas. Uma saída que não se consiga abrir (ecrã ou placa que já não existe, por exemplo)
// fica de fora e o motivo vai para `problems`.
struct BuiltOutputs {
  std::vector<std::unique_ptr<IOutput>> outputs;
  std::vector<std::string> problems;
};
BuiltOutputs buildOutputs(GpuDevice& gpu, const std::vector<EngineConfig::OutputSpec>& specs, const SdiBackend& sdi = systemSdi());

// As saídas gravadas em definicoes.json:
//   {"outputs":[{"display":1,"content":"fill"},
//               {"sdi":1,"id":1001,"format":"1080i50","keyer":"external","alpha":"premultiplied","queue":3}]}
// Vazio se não houver. Entradas que não se percebam são ignoradas.
std::vector<EngineConfig::OutputSpec> readSavedOutputs(const std::filesystem::path& settingsFile);

// As saídas na forma em que se gravam e em que a API as mostra (GET /api/outputs). Os relógios não entram.
nlohmann::json outputsJson(const std::vector<EngineConfig::OutputSpec>& specs);

// Grava as saídas (ecrãs e placas SDI) em definicoes.json, sem mexer no resto do ficheiro.
bool saveOutputs(const std::filesystem::path& settingsFile, const std::vector<EngineConfig::OutputSpec>& specs);

// A entrada SDI de fundo dos monitores, em definicoes.json: {"input":{"device":3,"id":1234}}. Sem "input", não há.
std::optional<SdiInputSpec> readSavedInput(const std::filesystem::path& settingsFile);
// Grava (ou, com nullopt, tira) a entrada, sem mexer no resto do ficheiro.
bool saveInput(const std::filesystem::path& settingsFile, const std::optional<SdiInputSpec>& input);

// Lê e valida um pedido de saída SDI ({"sdi":1,"format":"1080i50", …}) contra as placas que existem.
// Devolve o motivo da recusa, em português, ou vazio se estiver bem; nesse caso `spec` fica preenchido,
// com o número e o identificador da placa encontrada. Se vier "id", é ele que escolhe a placa: se essa
// placa já não estiver ligada o pedido é recusado, em vez de ir para outra com o mesmo número.
// Lê "color" (rec709, rec2020, hlg, pq) e "range" (full, legal) de uma saída, se vierem. Devolve o erro em português, ou "" se estiver bem.
std::string parseColorFields(const nlohmann::json& entry, OutputColor& color);

std::string parseSdiEntry(const nlohmann::json& entry, const SdiDevices& devices, SdiSpec& spec);

// As placas SDI como a API as mostra em GET /api/sdi.
std::string sdiDevicesJson(const SdiDevices& devices);

}  // namespace smartcg
