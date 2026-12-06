#pragma once

#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "engine_client.h"

// Operar (provisório até à fase 4): escolher uma cena, preencher os campos, pôr no ar e tirar do ar,
// com o monitor de Programa e a lista do que está no ar.
class OperatePage : public QWidget {
  Q_OBJECT
 public:
  explicit OperatePage(EngineClient* client, const QString& workspace, QWidget* parent = nullptr);

 private:
  void showScenes(const QJsonArray& scenes);
  void showSelectedScene();
  void showOnAir(const QJsonObject& state);
  void showProgram(const QImage& image);
  void take();
  void updateButtons();
  QString sceneName(const QString& id) const;

  EngineClient* client_;
  QJsonArray scenes_, onAir_;
  QImage program_;

  QListWidget* sceneList_;
  QLabel* scenesEmpty_;
  QLabel* sceneTitle_;
  QLabel* sceneHint_;
  QVBoxLayout* fieldsLayout_;
  QMap<QString, QLineEdit*> fieldEdits_;
  QSpinBox* layer_;
  QPushButton* takeButton_;
  QPushButton* outButton_;
  QPushButton* clearButton_;
  QLabel* monitor_;
  QVBoxLayout* onAirLayout_;
  QTimer programTimer_;
};
