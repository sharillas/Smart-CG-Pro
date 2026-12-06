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

#include <QJsonObject>
#include <QSpinBox>

// Saídas: o que cada ecrã mostra (nada, fill, fill straight ou key) e a placa SDI com o seu keyer.
class OutputsPage : public QWidget {
  Q_OBJECT
 public:
  explicit OutputsPage(EngineClient* client, QWidget* parent = nullptr);

  // O que o motor disse, e o que "Aplicar saídas" enviaria. Públicos para os testes.
  void showSdi(const QJsonObject& sdi);           // GET /api/sdi
  void showApplied(const QJsonArray& outputs);    // GET /api/outputs
  void showActive(const QJsonObject& state);      // o estado
  QJsonArray selectedOutputs() const;             // ecrãs escolhidos + placa SDI
  void applyNow() { apply(); }
  void markSdiTouched() { sdiTouched_ = true; }   // o operador mexeu na secção SDI: o estado deixa de a acertar

 Q_SIGNALS:
  void notice(const QString& message);

 private:
  void showDisplays(const QJsonArray& displays);
  void apply();
  void sdiDeviceChanged();   // refaz os formatos, os modos de keyer e a indicação dos cabos
  void sdiKeyerChanged();
  QJsonObject sdiDevice() const;  // a placa escolhida; vazio se "Não usar"
  void selectSdi(int device, const QString& format, const QString& keyer, const QString& alpha, int queue);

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

  // Placa SDI
  QComboBox *sdiDevice_, *sdiFormat_, *sdiKeyer_, *sdiAlpha_;
  QSpinBox* sdiQueue_;
  QLabel *sdiNotice_, *sdiStatus_;
  QJsonArray sdiDevices_;      // as placas que o motor vê
  QString sdiUnavailable_;     // porque é que não há placas para escolher; vazio se há
  QJsonObject appliedSdi_;     // a saída SDI pedida ao motor (keyer e fila só vêm daqui)
  bool sdiTouched_ = false;
  bool sdiListed_ = false;     // o motor já disse que placas há (mesmo que não haja nenhuma)
};
