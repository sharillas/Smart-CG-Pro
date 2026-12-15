#pragma once

#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QWidget>

#include "engine_client.h"

// Sistema: versão, gráfica e números do motor.
class SystemPage : public QWidget {
  Q_OBJECT
 public:
  explicit SystemPage(EngineClient* client, const QString& workspace, QWidget* parent = nullptr);

  // O que GET /api/links e GET /api/data dizem: o estado dos leitores de rede e das fontes de dados.
  void showLinks(const QJsonObject& links);
  void showData(const QJsonObject& report);
  void showMos(const QJsonObject& mos);  // o que GET /api/mos diz
  void showInput(const QJsonObject& input);  // o que GET /api/input diz: a entrada SDI de fundo dos monitores

 private:
  void showState(const QJsonObject& state);
  void showProblems();

  QLabel *engine_, *adapter_, *resolution_, *fps_, *render_, *frames_;
  QLabel *osc_, *rosstalk_, *tally_, *mos_, *lastMos_, *data_, *lastTrigger_, *problems_;
  QLabel* input_;
  QComboBox* inputDevice_;
  QPushButton *openInput_, *closeInput_;
  QWidget* problemsName_;
  QStringList linkProblems_, dataProblems_, mosProblems_;
};
