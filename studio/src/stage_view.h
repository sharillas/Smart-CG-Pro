#pragma once

#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>

#include "monitor_view.h"

// A caixa de um nó no palco, em coordenadas da cena.
struct StageBox {
  QString id;
  QRectF rect;
  bool visible = true;
  bool resizable = false;  // tem pegas: retângulos, elipses e imagens
};

// O palco do editor: a imagem que o motor desenha, com a seleção por cima. Clicar escolhe o nó de cima,
// arrastar move-o (o escolhido arrasta-se mesmo tapado por outro), as pegas redimensionam, as setas movem
// 1 px (10 com Shift).
// O palco não muda a cena: avisa do que o utilizador fez, em coordenadas da cena, e quem o usa decide.
class StageView : public MonitorView {
  Q_OBJECT
 public:
  explicit StageView(QWidget* parent = nullptr);

  void setSceneSize(const QSize& size);
  void setBoxes(const QList<StageBox>& boxes);  // pela ordem de desenho: a última fica por cima
  void setSelected(const QString& id);
  QString selected() const { return selected_; }

  // De coordenadas da cena para as do widget e ao contrário. A cena ajusta-se inteira à imagem, centrada.
  QRectF toWidget(const QRectF& scene) const;
  QPointF toScene(const QPointF& widget) const;
  QString nodeAt(const QPointF& widget) const;  // o nó visível de cima nesse ponto; vazio se não houver

 Q_SIGNALS:
  void nodeClicked(const QString& id);  // vazio: clicou fora de todos
  void dragStarted(const QString& id);
  void moved(const QString& id, const QPointF& topLeft);  // onde o canto de cima à esquerda da caixa fica
  void resized(const QString& id, const QRectF& rect);
  void dragFinished(const QString& id);
  void nudged(int dx, int dy);
  void deleteRequested();

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;

 private:
  enum Handle { None = -1, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left };
  const StageBox* box(const QString& id) const;
  QRectF handleRect(const QRectF& widgetBox, int handle) const;
  int handleAt(const QPointF& widget) const;
  double scale() const;

  QSize sceneSize_{1920, 1080};
  QList<StageBox> boxes_;
  QString selected_, dragging_;
  QString clickOnRelease_;  // o elemento de cima, a escolher se o botão for largado sem arrastar
  int handle_ = None;
  QPointF pressScene_;
  QRectF pressBox_;
  bool moving_ = false;
};
