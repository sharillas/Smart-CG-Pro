#pragma once

#include <smartcg/outputs/sdi_input.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "frame_loop.h"

namespace smartcg {

// De onde vêm as entradas. A sério é o controlador das placas; nos testes é um simulado.
struct InputBackend {
  std::function<SdiInputs()> list;
  std::function<std::unique_ptr<ISdiInput>(const SdiInputSpec&, std::string&)> open;
};
InputBackend systemInput();

// A entrada SDI que serve de fundo ao Programa e à Antevisão nos monitores (nunca vai para as saídas).
// O pedido grava-se em definicoes.json e volta a abrir-se no arranque. Usar sempre do fio dos pedidos.
class InputService {
 public:
  InputService(FrameLoop& loop, std::filesystem::path settingsFile, InputBackend backend = systemInput());

  // Abre a entrada gravada, se houver. Se não abrir, o motivo fica no estado e o pedido continua gravado.
  void start();

  struct Result {
    int status = 200;
    std::string error;
  };
  // POST /api/input: {"input":{"device":3}} (ou "id") abre; {"input":null} fecha. Se não abrir, nada muda.
  Result apply(const std::string& body);

  // GET /api/input: o pedido, o motivo de não estar aberta, o sinal que chega, e as placas com entrada.
  std::string json() const;

 private:
  std::string open(const SdiInputSpec& spec, SdiInputSpec& found);  // o motivo de falhar, ou vazio

  FrameLoop& loop_;
  std::filesystem::path settingsFile_;
  InputBackend backend_;
  std::optional<SdiInputSpec> requested_;
  std::string problem_;
};

}  // namespace smartcg
