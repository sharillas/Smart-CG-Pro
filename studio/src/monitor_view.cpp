#include "monitor_view.h"

#include <QPainter>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

MonitorSource::~MonitorSource() { close(); }

void MonitorSource::close() {
  if (base_) UnmapViewOfFile(base_);
  if (mapping_) CloseHandle(static_cast<HANDLE>(mapping_));
  base_ = nullptr;
  mapping_ = nullptr;
  bytes_ = 0;
  layout_ = {};
  name_.clear();
  for (std::uint64_t& frame : frames_) frame = 0;
}

void MonitorSource::open(const QString& name) {
  close();
  if (name.isEmpty()) return;
  HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, reinterpret_cast<const wchar_t*>(name.utf16()));
  if (!mapping) return;
  const void* base = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
  MEMORY_BASIC_INFORMATION info{};
  if (!base || VirtualQuery(base, &info, sizeof info) == 0 || !smartcg::monitorLayout(base, info.RegionSize, layout_)) {
    if (base) UnmapViewOfFile(base);
    CloseHandle(mapping);
    layout_ = {};
    return;
  }
  mapping_ = mapping;
  base_ = base;
  bytes_ = info.RegionSize;
  name_ = name;
  scratch_.resize(static_cast<std::size_t>(layout_.width) * static_cast<std::size_t>(layout_.height) * 4);
}

bool MonitorSource::read(int index, QImage& image) {
  if (!base_ || index < 0 || index >= 8) return false;
  if (!smartcg::readImage(base_, bytes_, index, scratch_.data(), &frames_[index])) return false;
  image = QImage(scratch_.data(), layout_.width, layout_.height, layout_.width * 4, QImage::Format_ARGB32_Premultiplied).copy();
  return true;
}

MonitorView::MonitorView(QWidget* parent) : QWidget(parent) {
  QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  policy.setHeightForWidth(true);
  setSizePolicy(policy);
}

void MonitorView::setImage(const QImage& image) {
  image_ = image;
  update();
}

void MonitorView::clearImage() {
  image_ = QImage();
  update();
}

void MonitorView::setMessage(const QString& message) {
  if (message_ == message) return;
  message_ = message;
  update();
}

void MonitorView::setMargins(bool on) {
  margins_ = on;
  update();
}

void MonitorView::setChecker(bool on) {
  checker_ = on;
  update();
}

QRect MonitorView::pictureRect() const {
  const QSize aspect = image_.isNull() ? QSize(16, 9) : image_.size();
  const QSize fitted = aspect.scaled(size(), Qt::KeepAspectRatio);
  return QRect(QPoint((width() - fitted.width()) / 2, (height() - fitted.height()) / 2), fitted);
}

QRectF MonitorView::actionSafe(const QRectF& picture) {
  return picture.adjusted(picture.width() * 0.035, picture.height() * 0.035, -picture.width() * 0.035, -picture.height() * 0.035);
}

QRectF MonitorView::graphicsSafe(const QRectF& picture) {
  return picture.adjusted(picture.width() * 0.05, picture.height() * 0.05, -picture.width() * 0.05, -picture.height() * 0.05);
}

void MonitorView::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.fillRect(rect(), QColor(0x1E, 0x1B, 0x18));
  const QRect picture = pictureRect();
  if (picture.isEmpty()) return;

  if (checker_) {
    // Xadrez: deixa ver o que é transparente.
    const int tile = 12;
    painter.setClipRect(picture);
    for (int y = picture.top(), row = 0; y <= picture.bottom(); y += tile, row++)
      for (int x = picture.left(), column = 0; x <= picture.right(); x += tile, column++)
        painter.fillRect(x, y, tile, tile, (row + column) % 2 == 0 ? QColor(0x3A, 0x36, 0x32) : QColor(0x2E, 0x2B, 0x28));
    painter.setClipping(false);
  } else {
    painter.fillRect(picture, Qt::black);
  }

  if (!image_.isNull()) {
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(picture, image_);
  }

  if (margins_) {
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(255, 255, 255, 110), 1));
    painter.drawRect(actionSafe(picture).toRect());
    painter.setPen(QPen(QColor(0x3F, 0xC1, 0xF2, 200), 1));
    painter.drawRect(graphicsSafe(picture).toRect());
  }

  if (!message_.isEmpty()) {
    painter.setPen(QColor(0xC9, 0xC3, 0xBB));
    painter.drawText(picture.adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap, message_);
  }
}
