#include "rundown_model.h"

#include <QMimeData>
#include <QPainter>

namespace {
const QString kMime = QStringLiteral("application/x-smartcg-item");
}

RundownModel::RundownModel(QObject* parent) : QAbstractListModel(parent) {}

void RundownModel::setRundown(const QJsonObject& rundown) {
  const QJsonArray items = rundown.value(QStringLiteral("items")).toArray();
  const QString cursor = rundown.value(QStringLiteral("cursor")).toString();
  // Com os mesmos itens pela mesma ordem só mudam os dados: a lista não perde a posição nem a seleção.
  bool sameOrder = items.size() == items_.size();
  for (qsizetype i = 0; sameOrder && i < items.size(); i++)
    sameOrder = items[i].toObject().value(QStringLiteral("id")) == items_[i].toObject().value(QStringLiteral("id"));
  if (!sameOrder) {
    beginResetModel();
    items_ = items;
    cursor_ = cursor;
    endResetModel();
    return;
  }
  if (items == items_ && cursor == cursor_) return;
  items_ = items;
  cursor_ = cursor;
  if (!items_.isEmpty()) Q_EMIT dataChanged(index(0), index(static_cast<int>(items_.size()) - 1));
}

QJsonObject RundownModel::itemAt(int row) const { return row >= 0 && row < items_.size() ? items_[row].toObject() : QJsonObject(); }

QJsonObject RundownModel::item(const QString& id) const { return itemAt(rowOf(id)); }

int RundownModel::rowOf(const QString& id) const {
  for (qsizetype i = 0; i < items_.size(); i++)
    if (items_[i].toObject().value(QStringLiteral("id")).toString() == id) return static_cast<int>(i);
  return -1;
}

QString RundownModel::idAt(int row) const { return itemAt(row).value(QStringLiteral("id")).toString(); }

int RundownModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : static_cast<int>(items_.size()); }

QVariant RundownModel::data(const QModelIndex& index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= items_.size()) return {};
  const QJsonObject item = items_[index.row()].toObject();
  switch (role) {
    case Qt::DisplayRole:
    case TitleRole:
      return item.value(QStringLiteral("title")).toString();
    case IdRole:
      return item.value(QStringLiteral("id")).toString();
    case SceneNameRole:
      return item.value(QStringLiteral("sceneName")).toString();
    case LayerRole:
      return item.value(QStringLiteral("layer")).toInt();
    case KeyRole:
      return item.value(QStringLiteral("key")).toString();
    case DurationRole:
      return item.value(QStringLiteral("duration")).toDouble();
    case StatusRole:
      return item.value(QStringLiteral("status")).toString();
    case DirtyRole:
      return item.value(QStringLiteral("dirty")).toBool();
    case ProblemRole:
      return item.value(QStringLiteral("problem")).toString();
    case CursorRole:
      return item.value(QStringLiteral("id")).toString() == cursor_;
    case NumberRole:
      return index.row() + 1;
    case SearchRole: {
      QStringList parts{item.value(QStringLiteral("title")).toString(), item.value(QStringLiteral("name")).toString(),
                        item.value(QStringLiteral("sceneName")).toString()};
      const QJsonObject fields = item.value(QStringLiteral("fields")).toObject();
      for (auto it = fields.begin(); it != fields.end(); ++it) parts.append(it.value().toString());
      return parts.join(QLatin1Char('\n'));
    }
    case Qt::ToolTipRole: {
      const QString problem = item.value(QStringLiteral("problem")).toString();
      return problem.isEmpty() ? QVariant() : QVariant(QStringLiteral("Este item não pode ir para o ar: %1").arg(problem));
    }
    default:
      return {};
  }
}

Qt::ItemFlags RundownModel::flags(const QModelIndex& index) const {
  if (!index.isValid()) return Qt::ItemIsDropEnabled;  // largar entre linhas
  return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
}

QStringList RundownModel::mimeTypes() const { return {kMime}; }

QMimeData* RundownModel::mimeData(const QModelIndexList& indexes) const {
  auto* data = new QMimeData;
  if (!indexes.isEmpty()) data->setData(kMime, idAt(indexes.first().row()).toUtf8());
  return data;
}

bool RundownModel::dropMimeData(const QMimeData* data, Qt::DropAction action, int row, int, const QModelIndex& parent) {
  if (action != Qt::MoveAction || !data || !data->hasFormat(kMime)) return false;
  const QString id = QString::fromUtf8(data->data(kMime));
  const int from = rowOf(id);
  if (from < 0) return false;
  // `row` é a linha antes da qual se largou; -1 quer dizer no fim (ou em cima de `parent`).
  int target = row >= 0 ? row : parent.isValid() ? parent.row() : static_cast<int>(items_.size());
  if (target > from) target--;  // o item sai de cima: as linhas de baixo sobem uma
  if (target != from) Q_EMIT moveRequested(id, target);
  return false;  // a vista não mexe em nada: a ordem nova vem do motor
}

QString RundownFilter::folded(const QString& text) {
  QString out;
  for (const QChar c : text.normalized(QString::NormalizationForm_D))
    if (c.category() != QChar::Mark_NonSpacing) out.append(c.toLower());
  return out;
}

void RundownFilter::setQuery(const QString& query) {
  const QString clean = folded(query.trimmed());
  if (clean == query_) return;
  query_ = clean;
  invalidateFilter();
}

bool RundownFilter::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
  if (query_.isEmpty()) return true;
  const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
  return folded(index.data(RundownModel::SearchRole).toString()).contains(query_);
}

QSize RundownDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const { return {option.rect.width(), 40}; }

void RundownDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const QRect row = option.rect.adjusted(2, 2, -2, -2);
  const bool cursor = index.data(RundownModel::CursorRole).toBool();
  const QString status = index.data(RundownModel::StatusRole).toString();
  const QString problem = index.data(RundownModel::ProblemRole).toString();

  // Fundo: o item da antevisão destaca-se, com uma barra ciano à esquerda.
  if (cursor || (option.state & QStyle::State_MouseOver)) {
    painter->setPen(Qt::NoPen);
    painter->setBrush(cursor ? QColor(0x3E, 0x3A, 0x36) : QColor(0x34, 0x31, 0x2E));
    painter->drawRoundedRect(row, 5, 5);
  }
  if (cursor) {
    painter->setBrush(QColor(0x3F, 0xC1, 0xF2));
    painter->drawRoundedRect(QRect(row.left(), row.top() + 4, 3, row.height() - 8), 1.5, 1.5);
  }

  QFont small = option.font;
  small.setPointSizeF(option.font.pointSizeF() * 0.8);
  QFont bold = option.font;
  bold.setWeight(QFont::DemiBold);
  const QColor textColor(0xF1, 0xEE, 0xEA), muted(0xC9, 0xC3, 0xBB);

  int right = row.right() - 8;
  // Uma etiqueta arredondada encostada à direita; devolve onde começa.
  const auto chip = [&](const QString& text, const QColor& background, const QColor& foreground, bool outline) {
    painter->setFont(small);
    const int width = QFontMetrics(small).horizontalAdvance(text) + 14;
    const QRect box(right - width, row.center().y() - 9, width, 19);
    if (outline) {
      painter->setBrush(Qt::NoBrush);
      painter->setPen(QPen(background, 1));
    } else {
      painter->setBrush(background);
      painter->setPen(Qt::NoPen);
    }
    painter->drawRoundedRect(box, 4, 4);
    painter->setPen(foreground);
    painter->drawText(box, Qt::AlignCenter, text);
    right = box.left() - 6;
  };

  chip(QStringLiteral("C%1").arg(index.data(RundownModel::LayerRole).toInt()), QColor(0x4A, 0x45, 0x3F), muted, true);
  const double duration = index.data(RundownModel::DurationRole).toDouble();
  if (duration > 0) chip(QStringLiteral("%1 s").arg(QString::number(duration, 'g', 4)), QColor(0x4A, 0x45, 0x3F), muted, true);
  const QString key = index.data(RundownModel::KeyRole).toString();
  if (!key.isEmpty()) chip(key, QColor(0x4A, 0x45, 0x3F), textColor, false);
  if (index.data(RundownModel::DirtyRole).toBool()) chip(QStringLiteral("ALTERADO"), QColor(0xE0, 0xA0, 0x30), QColor(0x1E, 0x1B, 0x18), false);
  if (status == QLatin1String("onair")) chip(QStringLiteral("NO AR"), QColor(0xC4, 0x30, 0x2B), Qt::white, false);
  else if (status == QLatin1String("leaving")) chip(QStringLiteral("A SAIR"), QColor(0x4A, 0x45, 0x3F), textColor, false);
  if (cursor) chip(QStringLiteral("ANTEVISÃO"), QColor(0x3F, 0xC1, 0xF2), QColor(0x3F, 0xC1, 0xF2), true);

  // À esquerda: número, título e cena (ou o motivo por que o item não pode ir para o ar).
  int left = row.left() + 12;
  painter->setFont(option.font);
  painter->setPen(muted);
  painter->drawText(QRect(left, row.top(), 30, row.height()), Qt::AlignVCenter | Qt::AlignLeft, QString::number(index.data(RundownModel::NumberRole).toInt()));
  left += 32;
  const int available = qMax(0, right - left);
  const QString title = index.data(RundownModel::TitleRole).toString();
  const QFontMetrics boldMetrics(bold);
  const QString shownTitle = boldMetrics.elidedText(title, Qt::ElideRight, available);
  painter->setFont(bold);
  painter->setPen(cursor ? QColor(0x3F, 0xC1, 0xF2) : textColor);
  painter->drawText(QRect(left, row.top(), available, row.height()), Qt::AlignVCenter | Qt::AlignLeft, shownTitle);
  left += boldMetrics.horizontalAdvance(shownTitle) + 8;
  if (right - left > 40) {
    const QString detail = problem.isEmpty() ? QStringLiteral("· %1").arg(index.data(RundownModel::SceneNameRole).toString()) : QStringLiteral("· %1").arg(problem);
    painter->setFont(option.font);
    painter->setPen(problem.isEmpty() ? muted : QColor(0xF0, 0x7A, 0x70));
    painter->drawText(QRect(left, row.top(), right - left, row.height()), Qt::AlignVCenter | Qt::AlignLeft,
                      QFontMetrics(option.font).elidedText(detail, Qt::ElideRight, right - left));
  }
  painter->restore();
}
