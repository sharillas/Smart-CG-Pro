#pragma once

#include <QString>

// Põe o motor a correr, através da guarda, se ainda não estiver.
class EngineLauncher {
 public:
  explicit EngineLauncher(QString workspace, int port = 5700);

  // Se a porta já responder não faz nada; senão lança a guarda (que lança o motor) e solta-se dela.
  // false se os programas não estiverem ao lado do Studio; error() diz porquê.
  bool ensureRunning();
  bool launched() const { return launched_; }  // foi este Studio que lançou o motor
  QString error() const { return error_; }

  // Documentos\Smart CG Pro.
  static QString defaultWorkspace();
  // Cria as subpastas e, da primeira vez, copia as cenas de exemplo.
  static void prepareWorkspace(const QString& workspace);

 private:
  QString workspace_;
  int port_;
  bool launched_ = false;
  QString error_;
};
