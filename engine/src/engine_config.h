#pragma once

#include <smartcg/outputs/sdi.h>
#include <smartcg/render/output_pass.h>

#include <QStringList>

#include <filesystem>
#include <vector>

namespace smartcg {

// O que a linha de comandos pede ao motor.
struct EngineConfig {
  std::filesystem::path workspace;
  std::filesystem::path library;  // os presets instalados; vazio = a pasta biblioteca ao lado do programa
  int port = 5700, width = 1920, height = 1080;

  struct OutputSpec {
    bool null = false;      // só relógio, sem imagem
    double nullFps = 50;
    int display = 0;        // ecrã, a partir de 1
    OutputContent content = OutputContent::Fill;
    OutputColor color{};    // a norma de cor e a gama do sinal de um ecrã (numa placa SDI vai em sdiSpec.color)
    bool sdi = false;       // placa SDI; o pedido está em sdiSpec
    SdiSpec sdiSpec{};
  };
  std::vector<OutputSpec> outputs;  // vazio: decide-se depois (definicoes.json, ou relógio a 50)

  bool warp = false, restore = true, versionOnly = false;
  bool listSdiOnly = false;  // --list-sdi: mostrar as placas SDI e sair
};

// Lê os argumentos (sem o nome do programa). Lança std::invalid_argument com uma mensagem em português.
EngineConfig parseArgs(const QStringList& args);

}  // namespace smartcg
