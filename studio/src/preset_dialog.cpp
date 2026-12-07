#include "preset_dialog.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QJsonObject>
#include <QPainter>
#include <QPixmap>
#include <QVBoxLayout>

#include "preset_preview.h"
#include "theme.h"
#include "widgets.h"

namespace {

constexpr int kRoleId = Qt::UserRole, kRoleIndex = Qt::UserRole + 1;  // índice em presets_; -1 = cena em branco
const QSize kThumbnail(256, 144);

QIcon blankIcon() {
  QImage image(kThumbnail, QImage::Format_ARGB32_Premultiplied);
  image.fill(QColor(theme::kPanel));
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(QPen(QColor(theme::kLine), 2, Qt::DashLine));
  painter.drawRoundedRect(image.rect().adjusted(8, 8, -8, -8), 8, 8);
  painter.setPen(QPen(QColor(theme::kMuted), 4, Qt::SolidLine, Qt::RoundCap));
  painter.drawLine(kThumbnail.width() / 2 - 16, kThumbnail.height() / 2, kThumbnail.width() / 2 + 16, kThumbnail.height() / 2);
  painter.drawLine(kThumbnail.width() / 2, kThumbnail.height() / 2 - 16, kThumbnail.width() / 2, kThumbnail.height() / 2 + 16);
  painter.end();
  return QIcon(QPixmap::fromImage(image));
}

}  // namespace

PresetDialog::PresetDialog(const QJsonArray& presets, QWidget* parent) : QDialog(parent), presets_(presets) {
  setWindowTitle(QStringLiteral("Nova cena"));
  resize(1000, 640);

  QStringList categoryNames;
  for (const auto& entry : presets_) {
    const QString category = entry.toObject().value(QStringLiteral("category")).toString(QStringLiteral("Outros"));
    if (!categoryNames.contains(category)) categoryNames.append(category);
    icons_.append(QIcon(QPixmap::fromImage(presetPreview(entry.toObject().value(QStringLiteral("scene")).toObject(), kThumbnail))));
  }

  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(16, 16, 16, 16);
  root->setSpacing(12);
  root->addWidget(ui::label(QStringLiteral("Escolha um ponto de partida: um preset já desenhado, ou uma cena em branco."), "muted"));

  auto* middle = new QHBoxLayout;
  middle->setSpacing(12);
  categories_ = new QListWidget;
  categories_->setObjectName(QStringLiteral("categoryList"));
  categories_->setFixedWidth(200);
  categories_->addItem(QStringLiteral("Todos"));
  categories_->addItems(categoryNames);
  middle->addWidget(categories_);

  list_ = new QListWidget;
  list_->setObjectName(QStringLiteral("presetList"));
  list_->setViewMode(QListView::IconMode);
  list_->setIconSize(kThumbnail);
  list_->setGridSize(QSize(kThumbnail.width() + 28, kThumbnail.height() + 56));
  list_->setResizeMode(QListView::Adjust);
  list_->setMovement(QListView::Static);
  list_->setWordWrap(true);
  list_->setUniformItemSizes(true);
  list_->setSpacing(4);
  middle->addWidget(list_, 1);
  root->addLayout(middle, 1);

  description_ = ui::label(QString(), nullptr);
  description_->setObjectName(QStringLiteral("presetDescription"));
  description_->setWordWrap(true);
  details_ = ui::label(QString(), "muted");
  details_->setObjectName(QStringLiteral("presetDetails"));
  details_->setWordWrap(true);
  root->addWidget(description_);
  root->addWidget(details_);

  auto* bottom = new QHBoxLayout;
  bottom->addWidget(ui::label(QStringLiteral("Nome da cena:")));
  name_ = new QLineEdit;
  name_->setObjectName(QStringLiteral("sceneName"));
  name_->setPlaceholderText(QStringLiteral("Por exemplo, Oráculo"));
  bottom->addWidget(name_, 1);
  auto* cancel = new QPushButton(QStringLiteral("Cancelar"));
  create_ = ui::accentButton(QStringLiteral("Criar cena"));
  create_->setObjectName(QStringLiteral("createSceneButton"));
  create_->setDefault(true);
  bottom->addSpacing(12);
  bottom->addWidget(cancel);
  bottom->addWidget(create_);
  root->addLayout(bottom);

  connect(categories_, &QListWidget::currentRowChanged, this, [this] { fillList(); });
  connect(list_, &QListWidget::currentItemChanged, this, [this] { selectionChanged(); });
  connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
    list_->setCurrentItem(item);
    if (create_->isEnabled()) finish();
    else name_->setFocus();  // a cena em branco precisa de um nome primeiro
  });
  connect(name_, &QLineEdit::textChanged, this, [this](const QString& text) { create_->setEnabled(!text.trimmed().isEmpty()); });
  connect(name_, &QLineEdit::returnPressed, this, [this] {
    if (create_->isEnabled()) finish();
  });
  connect(create_, &QPushButton::clicked, this, [this] { finish(); });
  connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

  create_->setEnabled(false);
  categories_->setCurrentRow(0);
  name_->setFocus();
}

void PresetDialog::fillList() {
  const int row = categories_->currentRow();
  const QString category = row > 0 ? categories_->item(row)->text() : QString();
  list_->clear();
  if (row <= 0) {
    auto* blank = new QListWidgetItem(blankIcon(), QStringLiteral("Cena em branco"));
    blank->setData(kRoleId, QString());
    blank->setData(kRoleIndex, -1);
    list_->addItem(blank);
  }
  for (int i = 0; i < presets_.size(); i++) {
    const QJsonObject preset = presets_[i].toObject();
    if (row > 0 && preset.value(QStringLiteral("category")).toString(QStringLiteral("Outros")) != category) continue;
    auto* item = new QListWidgetItem(icons_.value(i), preset.value(QStringLiteral("name")).toString());
    item->setData(kRoleId, preset.value(QStringLiteral("id")).toString());
    item->setData(kRoleIndex, i);
    item->setToolTip(preset.value(QStringLiteral("description")).toString());
    list_->addItem(item);
  }
  if (list_->count() > 0) list_->setCurrentRow(0);
}

void PresetDialog::selectionChanged() {
  const QListWidgetItem* item = list_->currentItem();
  if (!item) return;
  const int index = item->data(kRoleIndex).toInt();
  QString presetName, text, details;
  if (index < 0) {
    text = QStringLiteral("Uma cena vazia, para desenhar de raiz no Editor.");
  } else {
    const QJsonObject preset = presets_[index].toObject();
    presetName = preset.value(QStringLiteral("name")).toString();
    text = preset.value(QStringLiteral("description")).toString();
    QStringList fields;
    for (const auto& field : preset.value(QStringLiteral("fields")).toArray()) fields.append(field.toObject().value(QStringLiteral("title")).toString());
    details = QStringLiteral("%1×%2").arg(preset.value(QStringLiteral("width")).toInt()).arg(preset.value(QStringLiteral("height")).toInt());
    if (!fields.isEmpty()) details += QStringLiteral(" · Campos: ") + fields.join(QStringLiteral(", "));
    if (preset.value(QStringLiteral("user")).toBool()) details += QStringLiteral(" · O seu preset");
  }
  description_->setText(text);
  details_->setText(details);
  // O nome que o preset sugere só substitui o que lá estava se tiver sido sugerido por nós: o que o utilizador escreveu fica.
  if (name_->text().isEmpty() || name_->text() == autoName_) name_->setText(presetName);
  autoName_ = presetName;
}

void PresetDialog::finish() {
  const QListWidgetItem* item = list_->currentItem();
  if (!item || name_->text().trimmed().isEmpty()) return;
  presetId_ = item->data(kRoleId).toString();
  sceneName_ = name_->text().trimmed();
  accept();
}
