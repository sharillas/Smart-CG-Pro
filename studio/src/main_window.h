#pragma once

#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QWidget>

#include "engine_client.h"

// A janela do Studio: barra lateral (Operar, Saídas, Sistema) e o estado do motor.
class MainWindow : public QWidget {
  Q_OBJECT
 public:
  MainWindow(EngineClient* client, const QString& workspace, QWidget* parent = nullptr);

  void showPage(const QString& name);          // "operar" "saidas" "sistema"
  void showNotice(const QString& message);     // aviso em baixo, que desaparece sozinho
  void setShutdownOnClose(bool shutdown) { shutdownOnClose_ = shutdown; }

 protected:
  void closeEvent(QCloseEvent* event) override;

 private:
  void showEngine();
  void showPageAt(int index);

  EngineClient* client_;
  QStackedWidget* pages_;
  QList<QPushButton*> navigation_;
  QLabel *engineDot_, *engineText_, *notice_;
  QWidget* noticeBar_;
  QTimer noticeTimer_;
  bool shutdownOnClose_ = true;
};
