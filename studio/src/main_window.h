#pragma once

#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QWidget>

#include "engine_client.h"
#include "nav_icons.h"

class EditorPage;

// A janela do Studio: faixa de ícones (Operar, Editor, Saídas, Sistema) e o estado do motor.
class MainWindow : public QWidget {
  Q_OBJECT
 public:
  MainWindow(EngineClient* client, const QString& workspace, QWidget* parent = nullptr);

  void showPage(const QString& name);          // "operar" "editor" "saidas" "sistema"
  EditorPage* editor() { return editor_; }
  void showNotice(const QString& message);     // aviso em baixo, que desaparece sozinho
  void setShutdownOnClose(bool shutdown) { shutdownOnClose_ = shutdown; }

 protected:
  void closeEvent(QCloseEvent* event) override;

 private:
  void showEngine();
  void showPageAt(int index);
  void refreshNavigation();

  EngineClient* client_;
  EditorPage* editor_ = nullptr;
  QStackedWidget* pages_;
  QList<QPushButton*> navigation_;
  QStringList navTitles_;
  QList<ui::NavIcon> navIcons_;
  QList<bool> navBadges_;
  int currentPage_ = 0;
  QLabel *engineDot_, *engineText_, *notice_;
  QWidget* noticeBar_;
  QTimer noticeTimer_;
  bool shutdownOnClose_ = true;
};
