#include "nav_icons.h"

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>

namespace ui {

namespace {

constexpr int kSize = 24;   // píxeis lógicos
constexpr int kScale = 2;   // desenha-se ao dobro para ficar nítido em ecrãs densos

void draw(QPainter& p, NavIcon kind, const QColor& color) {
  QPen pen(color, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  p.setPen(pen);
  p.setBrush(Qt::NoBrush);
  switch (kind) {
    case NavIcon::Operate: {  // um ecrã com o "play"
      p.drawRoundedRect(QRectF(3, 5, 18, 14), 3, 3);
      QPainterPath triangle;
      triangle.moveTo(10, 9);
      triangle.lineTo(10, 15);
      triangle.lineTo(15.5, 12);
      triangle.closeSubpath();
      p.setBrush(color);
      p.drawPath(triangle);
      break;
    }
    case NavIcon::Editor: {  // uma caixa de seleção, com as pegas nos cantos
      p.drawRect(QRectF(6, 7, 12, 10));
      p.setBrush(color);
      for (const QPointF& corner : {QPointF(6, 7), QPointF(18, 7), QPointF(6, 17), QPointF(18, 17)}) p.drawRect(QRectF(corner.x() - 1.8, corner.y() - 1.8, 3.6, 3.6));
      break;
    }
    case NavIcon::Outputs: {  // um monitor
      p.drawRoundedRect(QRectF(3, 4, 18, 12), 2, 2);
      p.drawLine(QPointF(12, 16), QPointF(12, 20));
      p.drawLine(QPointF(8, 20), QPointF(16, 20));
      break;
    }
    case NavIcon::System: {  // três corrediças
      const double ys[] = {6.5, 12, 17.5};
      const double knobs[] = {8, 15.5, 10};
      p.setBrush(color);
      for (int i = 0; i < 3; i++) {
        p.drawLine(QPointF(4, ys[i]), QPointF(20, ys[i]));
        p.setBrush(QColor(0x2B, 0x29, 0x27));
        p.drawEllipse(QPointF(knobs[i], ys[i]), 2.4, 2.4);
      }
      break;
    }
  }
}

QPixmap pixmap(NavIcon kind, const QColor& color, bool badge) {
  QPixmap image(kSize * kScale, kSize * kScale);
  image.setDevicePixelRatio(kScale);
  image.fill(Qt::transparent);
  QPainter p(&image);
  p.setRenderHint(QPainter::Antialiasing);
  draw(p, kind, color);
  if (badge) {
    p.setPen(QPen(QColor(0x34, 0x31, 0x2E), 1.5));
    p.setBrush(QColor(0xE8, 0xA3, 0x3D));
    p.drawEllipse(QPointF(19.5, 4.5), 3.4, 3.4);
  }
  return image;
}

}  // namespace

QIcon navIcon(NavIcon kind, bool current, bool badge) {
  const QColor muted(0xC9, 0xC3, 0xBB), bright(0xF1, 0xEE, 0xEA), accent(0x3F, 0xC1, 0xF2);
  QIcon icon;
  // Normal: apagado; ao passar o rato (Active) acende; a página aberta fica ciano nos dois casos.
  icon.addPixmap(pixmap(kind, current ? accent : muted, badge), QIcon::Normal);
  icon.addPixmap(pixmap(kind, current ? accent : bright, badge), QIcon::Active);
  return icon;
}

}  // namespace ui
