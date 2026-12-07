#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

// A cena que o editor tem aberta: o JSON tal como fica gravado, com anular e refazer e o nó escolhido.
// Tudo o que muda a cena passa por aqui; quem a mostra ouve `changed`.
class SceneDocument : public QObject {
  Q_OBJECT
 public:
  using QObject::QObject;

  // Abre uma cena (lida do motor). Esquece o histórico. Uma cena feita à mão fica com as animações reconhecidas.
  void load(const QString& id, const QJsonObject& scene);
  void close();
  bool isOpen() const { return !id_.isEmpty(); }
  QString id() const { return id_; }
  QJsonObject scene() const { return scene_; }

  bool dirty() const { return scene_ != saved_; }  // diferente do que está gravado
  void markSaved() { markSaved(scene_); }
  void markSaved(const QJsonObject& saved);  // o que ficou gravado (pode já não ser o que está aberto)

  // Cada alteração é um passo de anular. Entre beginGroup e endGroup tudo conta como um só (um arrasto no
  // palco são muitas alterações e um passo).
  void beginGroup();
  void endGroup();
  bool canUndo() const { return !undo_.isEmpty(); }
  bool canRedo() const { return !redo_.isEmpty(); }
  void undo();
  void redo();

  // O nó escolhido; vazio se nenhum.
  QString selected() const { return selected_; }
  void select(const QString& nodeId);

  // Nós. A ordem da lista é a ordem de desenho: o último fica por cima.
  QJsonArray nodes() const { return scene_.value(QStringLiteral("nodes")).toArray(); }
  QJsonObject node(const QString& id) const;
  int indexOf(const QString& id) const;
  void setNodeValue(const QString& id, const QString& key, const QJsonValue& value);  // um valor nulo tira a chave
  void setNodeValues(const QString& id, const QJsonObject& values);
  QString addNode(const QString& kind, const QJsonObject& values = {});  // por cima de todos; fica escolhido; devolve o id
  void removeNode(const QString& id);
  QString duplicateNode(const QString& id);
  void moveNode(const QString& id, int toIndex);

  // A cena: "name", "width", "height", "defaultLayer".
  void setSceneValue(const QString& key, const QJsonValue& value);

  // Campos: o que o operador preenche.
  QJsonArray fields() const { return scene_.value(QStringLiteral("fields")).toArray(); }
  QJsonObject field(const QString& id) const;
  QString addField(const QString& title);
  // Mudar o texto por omissão ("default") de um campo muda também o texto dos elementos ligados a ele: o que
  // se vê no palco é o que um item novo traz.
  void setFieldValue(const QString& id, const QString& key, const QJsonValue& value);
  void removeField(const QString& id);  // os textos que o usavam ficam sem campo
  // Liga um texto a um campo (vazio: desliga). O texto passa a ser o do campo; se o campo ainda não tiver
  // texto por omissão, fica com o que o elemento tinha.
  void setNodeField(const QString& nodeId, const QString& fieldId);

  // Animação: a escolha da lista para um nó ("*" é a cena inteira), na entrada ("in") ou na saída ("out").
  void setAnimation(const QString& node, const QString& segment, const QJsonObject& choice);

 Q_SIGNALS:
  void changed();           // a cena mudou (também ao anular e refazer)
  void selectionChanged();
  void dirtyChanged(bool dirty);
  void historyChanged();

 private:
  void commit(const QJsonObject& next);
  void replaceNodes(const QJsonArray& nodes);
  QString freeId(const QString& base, const QJsonArray& taken) const;
  void afterChange(bool wasDirty);

  QString id_, selected_;
  QJsonObject scene_, saved_;
  QList<QJsonObject> undo_, redo_;
  int group_ = 0;
  QJsonObject groupStart_;
};
