#include "theme.h"

#include <QFont>
#include <QStyleFactory>

namespace theme {

QString styleSheet() {
  return QStringLiteral(R"(
* { color: #F1EEEA; }
QWidget { background: #2B2927; }
QLabel { background: transparent; }
QToolTip { background: #3E3A36; color: #F1EEEA; border: 1px solid #4A453F; padding: 4px 6px; }

#sidebar { background: #34312E; border-right: 1px solid #4A453F; }
#noticeBar { background: #3E3A36; border-top: 1px solid #C4302B; }
QFrame[panel="true"] { background: #34312E; border: 1px solid #4A453F; border-radius: 8px; }
QFrame[row="true"] { background: #3E3A36; border: none; border-radius: 6px; }

QLabel[role="brand"] { font-size: 12pt; font-weight: 600; }
QLabel[role="title"] { font-size: 15pt; font-weight: 600; }
QLabel[role="section"] { color: #C9C3BB; font-size: 9pt; font-weight: 600; }
QLabel[role="muted"] { color: #C9C3BB; }
QLabel[role="value"] { font-size: 11pt; }
QLabel[role="alert"] { color: #F07A70; font-weight: 600; }
QLabel[tag="onair"] { background: #C4302B; color: #FFFFFF; border-radius: 4px; padding: 2px 8px; font-size: 8pt; font-weight: 700; }
QLabel[tag="leaving"] { background: #4A453F; color: #F1EEEA; border-radius: 4px; padding: 2px 8px; font-size: 8pt; font-weight: 700; }
#itemBody, #onAirPanel { background: transparent; }
#monitor { background: #1E1B18; border: 1px solid #4A453F; border-radius: 6px; }

QPushButton { background: #3E3A36; border: 1px solid #4A453F; border-radius: 6px; padding: 7px 14px; }
QPushButton:hover { background: #4A453F; }
QPushButton:pressed { background: #2B2927; }
QPushButton:focus { border: 1px solid #3FC1F2; }
QPushButton:disabled { color: #8C867E; background: #34312E; }
QPushButton[accent="true"] { background: #3FC1F2; color: #1E1B18; border: 1px solid #3FC1F2; font-weight: 600; }
QPushButton[accent="true"]:hover { background: #6BD0F5; border-color: #6BD0F5; }
QPushButton[accent="true"]:pressed { background: #2FA9D8; }
QPushButton[accent="true"]:focus { border: 1px solid #F1EEEA; }
QPushButton[accent="true"]:disabled { background: #34312E; color: #8C867E; border-color: #4A453F; }
QPushButton[danger="true"] { background: #3E3A36; color: #F07A70; border: 1px solid #C4302B; font-weight: 600; }
QPushButton[danger="true"]:hover { background: #C4302B; color: #FFFFFF; }
QPushButton[danger="true"]:disabled { color: #8C867E; border-color: #4A453F; }
QPushButton[toggle="true"] { padding: 3px 9px; font-size: 8pt; }
QPushButton[toggle="true"]:checked { background: #2B2927; color: #3FC1F2; border-color: #3FC1F2; }
QPushButton[nav="true"] { background: transparent; border: 1px solid transparent; border-left: 3px solid transparent; border-radius: 6px; padding: 0; }
QPushButton[nav="true"]:hover { background: #3E3A36; }
QPushButton[nav="true"][current="true"] { background: #3E3A36; border-left: 3px solid #3FC1F2; }
QPushButton[nav="true"]:focus { border: 1px solid #3FC1F2; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox { background: #2B2927; border: 1px solid #4A453F; border-radius: 6px; padding: 6px 8px;
  selection-background-color: #3FC1F2; selection-color: #1E1B18; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border: 1px solid #3FC1F2; }
QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled { color: #8C867E; background: #34312E; }
QComboBox QAbstractItemView { background: #3E3A36; border: 1px solid #4A453F; selection-background-color: #3FC1F2; selection-color: #1E1B18; outline: none; }

QListWidget { background: #2B2927; border: 1px solid #4A453F; border-radius: 6px; outline: none; padding: 4px; }
QListWidget::item { padding: 8px 10px; border-radius: 4px; }
QListWidget::item:hover { background: #34312E; }
QListWidget::item:selected { background: #3E3A36; color: #3FC1F2; }
QListView, QTreeWidget { background: #2B2927; border: 1px solid #4A453F; border-radius: 6px; outline: none; padding: 4px; }
QListView:focus, QTreeWidget:focus { border: 1px solid #3FC1F2; }
QTreeWidget::item { padding: 5px 4px; }
QTreeWidget::item:selected { background: #3E3A36; color: #3FC1F2; }
QMenu { background: #3E3A36; border: 1px solid #4A453F; padding: 4px; }
QMenu::item { padding: 6px 18px; border-radius: 4px; }
QMenu::item:selected { background: #3FC1F2; color: #1E1B18; }
QMenu::item:disabled { color: #8C867E; }
QDialog { background: #2B2927; }
QScrollArea { border: none; background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: #4A453F; border-radius: 4px; min-height: 24px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QMessageBox, QMessageBox QLabel { background: #34312E; }
)");
}

void apply(QApplication& app) {
  app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
  QFont font(QStringLiteral("Segoe UI"));
  font.setPointSize(10);
  app.setFont(font);
  app.setStyleSheet(styleSheet());
}

}  // namespace theme
