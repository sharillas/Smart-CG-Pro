#pragma once

#include <smartcg/outputs/sdi.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace smartcg {

// A entrada SDI que serve de fundo à antevisão e ao programa nos monitores do Studio (docs/DESENHO-FASE-9.md).
// Nunca vai para as saídas. Como em sdi.h, quem usa este cabeçalho compila sempre; sem o SDK DeckLink as
// funções dizem que não há suporte.

struct SdiInputSpec {
  int device = 1;                 // número da placa, a partir de 1, pela ordem de listSdiInputs
  std::int64_t persistentId = 0;  // se não for 0, a placa procura-se primeiro por este identificador
};

struct SdiInputInfo {
  int index = 0;  // a partir de 1
  std::string name, model;
  std::int64_t persistentId = 0;
};

struct SdiInputs {
  SdiAvailability availability = SdiAvailability::NotBuilt;
  std::vector<SdiInputInfo> devices;  // as placas (ou conectores) que têm entrada
};

SdiInputs listSdiInputs();

// O último frame recebido, em BGRA opaco e já reduzido (nunca mais de 960 de largura).
struct SdiInputFrame {
  int width = 0, height = 0;
  std::uint64_t sequence = 0;  // sobe a cada frame novo; 0 antes do primeiro
  std::vector<std::uint8_t> bgra;
};

struct SdiInputStatus {
  bool signal = false;      // chega vídeo à entrada
  std::string format;       // "1080i50", como a placa o detetou; vazio se ainda não detetou nada
  std::uint64_t frames = 0; // frames recebidos
};

class ISdiInput {
 public:
  virtual ~ISdiInput() = default;
  virtual std::string name() const = 0;  // "DeckLink Duo 2 (3)"
  virtual SdiInputStatus status() const = 0;
  // Copia o último frame para `out` se for mais novo que `after`; false se não houver nenhum novo. Qualquer fio.
  virtual bool copyLatest(SdiInputFrame& out, std::uint64_t after) = 0;
};

// Abre a entrada (já a receber). Se não conseguir devolve nullptr e deixa o motivo em `problem`, em português.
std::unique_ptr<ISdiInput> openSdiInput(const SdiInputSpec& spec, std::string& problem);

}  // namespace smartcg
