#pragma once

#include <QDialog>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QString>

// "Nova cena": escolher um preset (ou uma cena em branco) e dar-lhe nome. À esquerda as categorias, ao centro
// as miniaturas, em baixo a descrição e o nome. Os presets vêm do motor (GET /api/presets).
class PresetDialog : public QDialog {
  Q_OBJECT
 public:
  explicit PresetDialog(const QJsonArray& presets, QWidget* parent = nullptr);

  // Depois de aceite: o id do preset escolhido ("" = cena em branco) e o nome, sem espaços nas pontas.
  QString presetId() const { return presetId_; }
  QString sceneName() const { return sceneName_; }

 private:
  void fillList();
  void selectionChanged();
  void finish();

  QJsonArray presets_;
  QList<QIcon> icons_;
  QListWidget *categories_ = nullptr, *list_ = nullptr;
  QLabel *description_ = nullptr, *details_ = nullptr;
  QLineEdit* name_ = nullptr;
  QPushButton* create_ = nullptr;
  QString autoName_, presetId_, sceneName_;
};
