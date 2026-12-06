#pragma once

#include <QComboBox>
#include <QJsonArray>
#include <QLabel>
#include <QList>
#include <QMap>
#include <QSet>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

#include "engine_client.h"

// Saídas: o que cada ecrã mostra (nada, fill, fill straight ou key).
class OutputsPage : public QWidget {
  Q_OBJECT
 public:
  explicit OutputsPage(EngineClient* client, QWidget* parent = nullptr);

 Q_SIGNALS:
  void notice(const QString& message);

 private:
  void showDisplays(const QJsonArray& displays);
  void showActive(const QJsonObject& state);
  void apply();

  EngineClient* client_;
  QVBoxLayout* displaysLayout_;
  QLabel* activeText_;
  QPushButton* applyButton_;
  struct Row {
    int display;
    QComboBox* content;
  };
  QList<Row> rows_;
  QMap<int, QString> active_;  // o que o motor diz que cada ecrã está a mostrar
  QSet<int> touched_;          // ecrãs em que o operador já mexeu e ainda não aplicou
};
