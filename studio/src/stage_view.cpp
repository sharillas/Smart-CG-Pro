#include "stage_view.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

namespace {
const double kHandle = 9;  // lado de uma pega, em píxeis do ecrã
}

StageView::StageView(QWidget* parent) : MonitorView(parent) {
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
}

void StageView::setSceneSize(const QSize& size) {
  if (size.width() > 0 && size.height() > 0) sceneSize_ = size;
  update();
}

void StageView::setBoxes(const QList<StageBox>& boxes) {
  boxes_ = boxes;
  update();
}

void StageView::setSelected(const QString& id) {
  if (selected_ == id) return;
  selected_ = id;
  update();
}

const StageBox* StageView::box(const QString& id) const {
  for (const StageBox& candidate : boxes_)
    if (candidate.id == id) return &candidate;
  return nullptr;
}

double StageView::scale() const {
  const QRect picture = pictureRect();
  return qMin(static_cast<double>(picture.width()) / sceneSize_.width(), static_cast<double>(picture.height()) / sceneSize_.height());
}

QRectF StageView::toWidget(const QRectF& scene) const {
  const QRect picture = pictureRect();
  const double s = scale();
  const double originX = picture.left() + (picture.width() - sceneSize_.width() * s) * 0.5;
  const double originY = picture.top() + (picture.height() - sceneSize_.height() * s) * 0.5;
  return QRectF(originX + scene.x() * s, originY + scene.y() * s, scene.width() * s, scene.height() * s);
}

QPointF StageView::toScene(const QPointF& widget) const {
  const QRect picture = pictureRect();
  const double s = scale();
  if (s <= 0) return {};
  const double originX = picture.left() + (picture.width() - sceneSize_.width() * s) * 0.5;
  const double originY = picture.top() + (picture.height() - sceneSize_.height() * s) * 0.5;
  return QPointF((widget.x() - originX) / s, (widget.y() - originY) / s);
}

QString StageView::nodeAt(const QPointF& widget) const {
  const QPointF point = toScene(widget);
  for (qsizetype i = boxes_.size() - 1; i >= 0; i--)
    if (boxes_[i].visible && boxes_[i].rect.contains(point)) return boxes_[i].id;
  return {};
}

QRectF StageView::handleRect(const QRectF& b, int handle) const {
  const double cx = b.center().x(), cy = b.center().y();
  QPointF at;
  switch (handle) {
    case TopLeft: at = b.topLeft(); break;
    case Top: at = QPointF(cx, b.top()); break;
    case TopRight: at = b.topRight(); break;
    case Right: at = QPointF(b.right(), cy); break;
    case BottomRight: at = b.bottomRight(); break;
    case Bottom: at = QPointF(cx, b.bottom()); break;
    case BottomLeft: at = b.bottomLeft(); break;
    default: at = QPointF(b.left(), cy); break;
  }
  return QRectF(at.x() - kHandle / 2, at.y() - kHandle / 2, kHandle, kHandle);
}

int StageView::handleAt(const QPointF& widget) const {
  const StageBox* chosen = box(selected_);
  if (!chosen || !chosen->resizable) return None;
  const QRectF b = toWidget(chosen->rect);
  for (int handle = TopLeft; handle <= Left; handle++)
    if (handleRect(b, handle).adjusted(-2, -2, 2, 2).contains(widget)) return handle;
  return None;
}

void StageView::paintEvent(QPaintEvent* event) {
  MonitorView::paintEvent(event);
  const StageBox* chosen = box(selected_);
  if (!chosen) return;
  QPainter painter(this);
  const QRectF b = toWidget(chosen->rect);
  painter.setBrush(Qt::NoBrush);
  painter.setPen(QPen(QColor(0x3F, 0xC1, 0xF2), 1.5));
  painter.drawRect(b);
  if (!chosen->resizable) return;
  painter.setPen(QPen(QColor(0x1E, 0x1B, 0x18), 1));
  painter.setBrush(QColor(0x3F, 0xC1, 0xF2));
  for (int handle = TopLeft; handle <= Left; handle++) painter.drawRect(handleRect(b, handle));
}

void StageView::mousePressEvent(QMouseEvent* event) {
  if (event->button() != Qt::LeftButton) return;
  setFocus();
  const QPointF at = event->position();
  handle_ = handleAt(at);
  const QString top = nodeAt(at);
  QString id = handle_ != None ? selected_ : top;
  // Carregar dentro do elemento escolhido pega nele, mesmo que haja outro por cima: é o que deixa arrastar um
  // elemento que ficou tapado. Se afinal for só um clique, sem arrastar, escolhe-se o de cima ao largar.
  clickOnRelease_.clear();
  const StageBox* chosen = box(selected_);
  if (handle_ == None && chosen && chosen->visible && chosen->rect.contains(toScene(at)) && top != selected_) {
    id = selected_;
    clickOnRelease_ = top;
  }
  Q_EMIT nodeClicked(id);
  const StageBox* pressed = box(id);
  if (!pressed) {
    dragging_.clear();
    return;
  }
  dragging_ = id;
  pressScene_ = toScene(at);
  pressBox_ = pressed->rect;
  moving_ = false;
}

void StageView::mouseMoveEvent(QMouseEvent* event) {
  const QPointF at = event->position();
  if (dragging_.isEmpty() || !(event->buttons() & Qt::LeftButton)) {
    // O cursor diz o que um clique faria.
    const int over = handleAt(at);
    if (over == TopLeft || over == BottomRight) setCursor(Qt::SizeFDiagCursor);
    else if (over == TopRight || over == BottomLeft) setCursor(Qt::SizeBDiagCursor);
    else if (over == Top || over == Bottom) setCursor(Qt::SizeVerCursor);
    else if (over == Left || over == Right) setCursor(Qt::SizeHorCursor);
    else if (!nodeAt(at).isEmpty()) setCursor(Qt::SizeAllCursor);
    else unsetCursor();
    return;
  }
  const QPointF delta = toScene(at) - pressScene_;
  // Um clique que treme um píxel não é um arrasto.
  if (!moving_ && qAbs(delta.x()) * scale() < 2 && qAbs(delta.y()) * scale() < 2) return;
  if (!moving_) {
    moving_ = true;
    Q_EMIT dragStarted(dragging_);
  }
  if (handle_ == None) {
    Q_EMIT moved(dragging_, pressBox_.topLeft() + delta);
    return;
  }
  QRectF r = pressBox_;
  if (handle_ == TopLeft || handle_ == Left || handle_ == BottomLeft) r.setLeft(qMin(r.left() + delta.x(), r.right() - 1));
  if (handle_ == TopRight || handle_ == Right || handle_ == BottomRight) r.setRight(qMax(r.right() + delta.x(), r.left() + 1));
  if (handle_ == TopLeft || handle_ == Top || handle_ == TopRight) r.setTop(qMin(r.top() + delta.y(), r.bottom() - 1));
  if (handle_ == BottomLeft || handle_ == Bottom || handle_ == BottomRight) r.setBottom(qMax(r.bottom() + delta.y(), r.top() + 1));
  Q_EMIT resized(dragging_, r);
}

void StageView::mouseReleaseEvent(QMouseEvent* event) {
  if (event->button() != Qt::LeftButton) return;
  if (moving_) Q_EMIT dragFinished(dragging_);
  else if (!clickOnRelease_.isEmpty()) Q_EMIT nodeClicked(clickOnRelease_);
  clickOnRelease_.clear();
  dragging_.clear();
  handle_ = None;
  moving_ = false;
}

void StageView::keyPressEvent(QKeyEvent* event) {
  const int step = event->modifiers() & Qt::ShiftModifier ? 10 : 1;
  switch (event->key()) {
    case Qt::Key_Left: Q_EMIT nudged(-step, 0); return;
    case Qt::Key_Right: Q_EMIT nudged(step, 0); return;
    case Qt::Key_Up: Q_EMIT nudged(0, -step); return;
    case Qt::Key_Down: Q_EMIT nudged(0, step); return;
    case Qt::Key_Delete:
    case Qt::Key_Backspace: Q_EMIT deleteRequested(); return;
    default: MonitorView::keyPressEvent(event);
  }
}
