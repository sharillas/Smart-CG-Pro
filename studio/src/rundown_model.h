#pragma once

#include <QAbstractListModel>
#include <QJsonArray>
#include <QJsonObject>
#include <QListView>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>

// Os itens do alinhamento, tal como o motor os envia, para a lista da página Operar.
class RundownModel : public QAbstractListModel {
  Q_OBJECT
 public:
  enum Role {
    IdRole = Qt::UserRole + 1,
    TitleRole,
    SceneNameRole,
    LayerRole,
    KeyRole,
    DurationRole,
    StatusRole,   // "", "onair", "leaving"
    DirtyRole,
    ProblemRole,
    CursorRole,   // é o item da antevisão
    NumberRole,   // a posição no alinhamento, a contar de 1 (não muda com a pesquisa)
    SearchRole,   // tudo aquilo por que se pode procurar o item
  };
  explicit RundownModel(QObject* parent = nullptr);

  void setRundown(const QJsonObject& rundown);
  QJsonObject itemAt(int row) const;
  QJsonObject item(const QString& id) const;
  int rowOf(const QString& id) const;  // -1 se não está
  QString idAt(int row) const;
  QString cursor() const { return cursor_; }

  int rowCount(const QModelIndex& parent = QModelIndex()) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  // Arrastar um item para outra linha pede a mudança ao motor; a lista só muda quando ele responder.
  Qt::ItemFlags flags(const QModelIndex& index) const override;
  Qt::DropActions supportedDropActions() const override { return Qt::MoveAction; }
  QStringList mimeTypes() const override;
  QMimeData* mimeData(const QModelIndexList& indexes) const override;
  bool dropMimeData(const QMimeData* data, Qt::DropAction action, int row, int column, const QModelIndex& parent) override;

 Q_SIGNALS:
  void moveRequested(const QString& id, int toIndex);

 private:
  QJsonArray items_;
  QString cursor_;
};

// A pesquisa: fica só com os itens que tenham o texto escrito, sem olhar a maiúsculas nem a acentos.
class RundownFilter : public QSortFilterProxyModel {
  Q_OBJECT
 public:
  using QSortFilterProxyModel::QSortFilterProxyModel;
  void setQuery(const QString& query);
  QString query() const { return query_; }
  static QString folded(const QString& text);  // minúsculas, sem acentos

 protected:
  bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

 private:
  QString query_;
};

// Cada linha: número, título, cena, etiquetas (NO AR, A SAIR, ALTERADO, ANTEVISÃO), tecla, tempo e camada.
class RundownDelegate : public QStyledItemDelegate {
  Q_OBJECT
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

// A lista do alinhamento. Escrever letras não salta para o item que comece por elas: as teclas são para operar.
class RundownView : public QListView {
  Q_OBJECT
 public:
  using QListView::QListView;
  void keyboardSearch(const QString&) override {}
};
