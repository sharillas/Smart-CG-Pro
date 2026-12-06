#pragma once

// Pequenas ajudas para montar as páginas com o mesmo aspeto.

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace ui {

inline QLabel* label(const QString& text, const char* role = nullptr, QWidget* parent = nullptr) {
  auto* l = new QLabel(text, parent);
  if (role) l->setProperty("role", role);
  return l;
}

inline QFrame* panel(QWidget* parent = nullptr) {
  auto* frame = new QFrame(parent);
  frame->setProperty("panel", true);
  return frame;
}

inline QPushButton* accentButton(const QString& text, QWidget* parent = nullptr) {
  auto* button = new QPushButton(text, parent);
  button->setProperty("accent", true);
  return button;
}

// Volta a aplicar a folha de estilos depois de mudar uma propriedade do widget.
inline void restyle(QWidget* widget) {
  widget->style()->unpolish(widget);
  widget->style()->polish(widget);
}

inline void clearLayout(QLayout* layout) {
  while (QLayoutItem* item = layout->takeAt(0)) {
    if (QWidget* widget = item->widget()) widget->deleteLater();
    if (QLayout* child = item->layout()) clearLayout(child);
    delete item;
  }
}

}  // namespace ui
