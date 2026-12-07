#include "preset_preview.h"

#include <QFont>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QLinearGradient>
#include <QPainter>

#include <algorithm>

namespace {

// "#RRGGBB" ou "#RRGGBBAA", como nas cenas (o Qt lê o alfa do outro lado, à frente).
QColor colorOf(const QString& text, const QColor& fallback) {
  if (!text.startsWith(QLatin1Char('#'))) return fallback;
  bool ok = false;
  if (text.size() == 7) {
    const QColor color(text);
    return color.isValid() ? color : fallback;
  }
  if (text.size() == 9) {
    const uint value = text.mid(1).toUInt(&ok, 16);
    if (!ok) return fallback;
    return QColor(static_cast<int>((value >> 24) & 0xFF), static_cast<int>((value >> 16) & 0xFF), static_cast<int>((value >> 8) & 0xFF),
                  static_cast<int>(value & 0xFF));
  }
  return fallback;
}

void drawText(QPainter& painter, const QJsonObject& node, double scale) {
  const QString text = node.value(QStringLiteral("text")).toString();
  if (text.isEmpty()) return;
  QFont font(node.value(QStringLiteral("fontFamily")).toString(QStringLiteral("Segoe UI")));
  font.setPixelSize(std::max(1, static_cast<int>(std::lround(node.value(QStringLiteral("fontSize")).toDouble(48) * scale))));
  font.setWeight(static_cast<QFont::Weight>(std::clamp(node.value(QStringLiteral("fontWeight")).toInt(400), 1, 1000)));
  painter.setFont(font);
  painter.setPen(colorOf(node.value(QStringLiteral("color")).toString(), Qt::white));
  const QFontMetricsF metrics(font);
  const double width = metrics.horizontalAdvance(text);
  const double maxWidth = node.value(QStringLiteral("maxWidth")).toDouble(0) * scale;
  const double squeeze = maxWidth > 0 && width > maxWidth ? maxWidth / width : 1.0;  // como no motor: aperta-se na horizontal
  const double drawn = width * squeeze;
  const QString align = node.value(QStringLiteral("align")).toString(QStringLiteral("left"));
  double x = node.value(QStringLiteral("x")).toDouble() * scale;
  if (align == QLatin1String("center")) x -= drawn / 2;
  else if (align == QLatin1String("right")) x -= drawn;
  const double y = node.value(QStringLiteral("y")).toDouble() * scale;
  painter.save();
  painter.translate(x, y + metrics.ascent());
  painter.scale(squeeze, 1.0);
  painter.drawText(QPointF(0, 0), text);
  painter.restore();
}

}  // namespace

QImage presetPreview(const QJsonObject& scene, const QSize& size) {
  QImage image(size, QImage::Format_ARGB32_Premultiplied);
  // Um fundo neutro, como um vídeo escuro: letras brancas e caixas claras vêem-se bem.
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::TextAntialiasing);
  QLinearGradient background(0, 0, 0, size.height());
  background.setColorAt(0, QColor(0x4A, 0x55, 0x66));
  background.setColorAt(1, QColor(0x2A, 0x30, 0x3B));
  painter.fillRect(image.rect(), background);

  const double sceneWidth = std::max(1, scene.value(QStringLiteral("width")).toInt(1920));
  const double scale = size.width() / sceneWidth;
  for (const auto& entry : scene.value(QStringLiteral("nodes")).toArray()) {
    const QJsonObject node = entry.toObject();
    if (node.contains(QStringLiteral("visible")) && !node.value(QStringLiteral("visible")).toBool(true)) continue;
    painter.setOpacity(std::clamp(node.value(QStringLiteral("opacity")).toDouble(1.0), 0.0, 1.0));
    const QString kind = node.value(QStringLiteral("kind")).toString();
    const QRectF box(node.value(QStringLiteral("x")).toDouble() * scale, node.value(QStringLiteral("y")).toDouble() * scale,
                     node.value(QStringLiteral("width")).toDouble() * scale, node.value(QStringLiteral("height")).toDouble() * scale);
    if (kind == QLatin1String("rect") || kind == QLatin1String("ellipse")) {
      const QColor fill = colorOf(node.value(QStringLiteral("fill")).toString(), Qt::white);
      painter.setPen(Qt::NoPen);
      painter.setBrush(fill);
      if (kind == QLatin1String("ellipse")) {
        painter.drawEllipse(box);
      } else {
        const double radius = node.value(QStringLiteral("radius")).toDouble(0) * scale;
        if (radius > 0) painter.drawRoundedRect(box, radius, radius);
        else painter.fillRect(box, fill);
      }
    } else if (kind == QLatin1String("text")) {
      drawText(painter, node, scale);
    }
  }
  painter.end();
  return image.convertToFormat(QImage::Format_ARGB32);
}
