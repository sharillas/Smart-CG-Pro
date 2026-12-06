#pragma once

#include <QLabel>
#include <QWidget>

#include "engine_client.h"

// Sistema: versão, gráfica e números do motor.
class SystemPage : public QWidget {
  Q_OBJECT
 public:
  explicit SystemPage(EngineClient* client, const QString& workspace, QWidget* parent = nullptr);

 private:
  void showState(const QJsonObject& state);

  QLabel *engine_, *adapter_, *resolution_, *fps_, *render_, *frames_;
};
