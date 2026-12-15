#include "scene_document.h"

#include "animation_presets.h"

namespace {
const int kMaxHistory = 200;

// Com que começa o id de um nó novo: "texto1", "forma2"…
QString baseFor(const QString& kind) {
  if (kind == QLatin1String("text")) return QStringLiteral("texto");
  if (kind == QLatin1String("image")) return QStringLiteral("imagem");
  if (kind == QLatin1String("video")) return QStringLiteral("video");
  if (kind == QLatin1String("ellipse")) return QStringLiteral("elipse");
  return QStringLiteral("forma");
}
}  // namespace

void SceneDocument::load(const QString& id, const QJsonObject& scene) {
  id_ = id;
  // As animações de uma cena feita à mão passam a aparecer na lista; as pistas ficam iguais.
  scene_ = animation::adopted(scene);
  saved_ = scene_;
  undo_.clear();
  redo_.clear();
  group_ = 0;
  selected_.clear();
  Q_EMIT changed();
  Q_EMIT selectionChanged();
  Q_EMIT dirtyChanged(false);
  Q_EMIT historyChanged();
}

void SceneDocument::close() { load(QString(), QJsonObject()); }

void SceneDocument::markSaved(const QJsonObject& saved) {
  const bool was = dirty();
  saved_ = saved;
  if (dirty() != was) Q_EMIT dirtyChanged(dirty());
}

void SceneDocument::afterChange(bool wasDirty) {
  if (!selected_.isEmpty() && indexOf(selected_) < 0) {
    selected_.clear();
    Q_EMIT selectionChanged();
  }
  Q_EMIT changed();
  if (dirty() != wasDirty) Q_EMIT dirtyChanged(dirty());
  Q_EMIT historyChanged();
}

void SceneDocument::commit(const QJsonObject& next) {
  if (!isOpen() || next == scene_) return;
  const bool wasDirty = dirty();
  if (group_ == 0) {
    undo_.append(scene_);
    if (undo_.size() > kMaxHistory) undo_.removeFirst();
    redo_.clear();
  }
  scene_ = next;
  afterChange(wasDirty);
}

void SceneDocument::beginGroup() {
  if (group_++ == 0) groupStart_ = scene_;
}

void SceneDocument::endGroup() {
  if (group_ == 0 || --group_ > 0) return;
  if (groupStart_ == scene_) return;  // nada mudou: não fica um passo vazio
  undo_.append(groupStart_);
  if (undo_.size() > kMaxHistory) undo_.removeFirst();
  redo_.clear();
  Q_EMIT historyChanged();
}

void SceneDocument::undo() {
  if (undo_.isEmpty() || group_ > 0) return;
  const bool wasDirty = dirty();
  redo_.append(scene_);
  scene_ = undo_.takeLast();
  afterChange(wasDirty);
}

void SceneDocument::redo() {
  if (redo_.isEmpty() || group_ > 0) return;
  const bool wasDirty = dirty();
  undo_.append(scene_);
  scene_ = redo_.takeLast();
  afterChange(wasDirty);
}

void SceneDocument::select(const QString& nodeId) {
  const QString next = indexOf(nodeId) >= 0 ? nodeId : QString();
  if (next == selected_) return;
  selected_ = next;
  Q_EMIT selectionChanged();
}

QJsonObject SceneDocument::node(const QString& id) const {
  const int index = indexOf(id);
  return index < 0 ? QJsonObject() : nodes()[index].toObject();
}

int SceneDocument::indexOf(const QString& id) const {
  if (id.isEmpty()) return -1;
  const QJsonArray all = nodes();
  for (qsizetype i = 0; i < all.size(); i++)
    if (all[i].toObject().value(QStringLiteral("id")).toString() == id) return static_cast<int>(i);
  return -1;
}

// Troca os nós e refaz as pistas: um nó que saiu leva as suas animações.
void SceneDocument::replaceNodes(const QJsonArray& nodes) {
  QJsonObject next = scene_;
  next.insert(QStringLiteral("nodes"), nodes);
  commit(animation::withSegments(next));
}

void SceneDocument::setNodeValue(const QString& id, const QString& key, const QJsonValue& value) {
  // Um valor indefinido não chega a entrar num objeto JSON: segue como nulo, que é o que tira a chave.
  setNodeValues(id, QJsonObject{{key, value.isUndefined() ? QJsonValue(QJsonValue::Null) : value}});
}

void SceneDocument::setNodeValues(const QString& id, const QJsonObject& values) {
  const int index = indexOf(id);
  if (index < 0) return;
  QJsonArray all = nodes();
  QJsonObject edited = all[index].toObject();
  for (auto it = values.begin(); it != values.end(); ++it) {
    if (it.value().isNull()) edited.remove(it.key());
    else edited.insert(it.key(), it.value());
  }
  all[index] = edited;
  QJsonObject next = scene_;
  next.insert(QStringLiteral("nodes"), all);
  commit(next);
}

QString SceneDocument::freeId(const QString& base, const QJsonArray& taken) const {
  const auto used = [&](const QString& candidate) {
    for (const auto& entry : taken)
      if (entry.toObject().value(QStringLiteral("id")).toString() == candidate) return true;
    return false;
  };
  for (int n = 1; n < 100000; n++) {
    const QString candidate = QStringLiteral("%1%2").arg(base).arg(n);
    if (!used(candidate)) return candidate;
  }
  return base;
}

QString SceneDocument::addNode(const QString& kind, const QJsonObject& values) {
  if (!isOpen()) return {};
  const int sceneWidth = scene_.value(QStringLiteral("width")).toInt(1920), sceneHeight = scene_.value(QStringLiteral("height")).toInt(1080);
  QJsonArray all = nodes();
  const QString id = freeId(baseFor(kind), all);
  // Um ponto de partida que se vê logo: ao centro, com um tamanho razoável para a resolução da cena.
  QJsonObject created{{"id", id}, {"kind", kind}};
  if (kind == QLatin1String("text")) {
    created.insert(QStringLiteral("x"), qRound(sceneWidth * 0.1));
    created.insert(QStringLiteral("y"), qRound(sceneHeight * 0.45));
    created.insert(QStringLiteral("text"), QStringLiteral("Texto"));
    created.insert(QStringLiteral("fontFamily"), QStringLiteral("Arial"));
    created.insert(QStringLiteral("fontSize"), qRound(sceneHeight * 0.06));
    created.insert(QStringLiteral("fontWeight"), 700);
    created.insert(QStringLiteral("color"), QStringLiteral("#FFFFFF"));
  } else if (kind == QLatin1String("image") || kind == QLatin1String("video")) {
    created.insert(QStringLiteral("x"), qRound(sceneWidth * 0.1));
    created.insert(QStringLiteral("y"), qRound(sceneHeight * 0.1));
  } else {
    created.insert(QStringLiteral("x"), qRound(sceneWidth * 0.1));
    created.insert(QStringLiteral("y"), qRound(sceneHeight * 0.7));
    created.insert(QStringLiteral("width"), kind == QLatin1String("ellipse") ? qRound(sceneHeight * 0.2) : qRound(sceneWidth * 0.5));
    created.insert(QStringLiteral("height"), kind == QLatin1String("ellipse") ? qRound(sceneHeight * 0.2) : qRound(sceneHeight * 0.14));
    created.insert(QStringLiteral("fill"), QStringLiteral("#12355B"));
  }
  for (auto it = values.begin(); it != values.end(); ++it) created.insert(it.key(), it.value());
  all.append(created);
  replaceNodes(all);
  select(id);
  return id;
}

void SceneDocument::removeNode(const QString& id) {
  const int index = indexOf(id);
  if (index < 0) return;
  QJsonArray all = nodes();
  all.removeAt(index);
  replaceNodes(all);
}

QString SceneDocument::duplicateNode(const QString& id) {
  const int index = indexOf(id);
  if (index < 0) return {};
  QJsonArray all = nodes();
  QJsonObject copy = all[index].toObject();
  const QString copyId = freeId(baseFor(copy.value(QStringLiteral("kind")).toString()), all);
  copy.insert(QStringLiteral("id"), copyId);
  // A cópia fica um pouco ao lado, para se ver que são duas.
  copy.insert(QStringLiteral("x"), copy.value(QStringLiteral("x")).toDouble() + 20);
  copy.insert(QStringLiteral("y"), copy.value(QStringLiteral("y")).toDouble() + 20);
  if (!copy.value(QStringLiteral("name")).toString().isEmpty()) copy.insert(QStringLiteral("name"), copy.value(QStringLiteral("name")).toString() + QStringLiteral(" (cópia)"));
  all.insert(index + 1, copy);
  replaceNodes(all);
  select(copyId);
  return copyId;
}

void SceneDocument::moveNode(const QString& id, int toIndex) {
  const int from = indexOf(id);
  if (from < 0) return;
  QJsonArray all = nodes();
  const int to = qBound(0, toIndex, static_cast<int>(all.size()) - 1);
  if (to == from) return;
  const QJsonValue moved = all[from];
  all.removeAt(from);
  all.insert(to, moved);
  replaceNodes(all);
}

void SceneDocument::setSceneValue(const QString& key, const QJsonValue& value) {
  QJsonObject next = scene_;
  next.insert(key, value);
  commit(next);
}

QString SceneDocument::addField(const QString& title) {
  if (!isOpen()) return {};
  QJsonArray all = fields();
  QString id;
  for (int n = 0; n < 1000 && id.isEmpty(); n++) {
    const QString candidate = QStringLiteral("f%1").arg(n);
    bool used = false;
    for (const auto& entry : all) used = used || entry.toObject().value(QStringLiteral("id")).toString() == candidate;
    if (!used) id = candidate;
  }
  all.append(QJsonObject{{"id", id}, {"title", title}, {"type", "text"}, {"default", ""}});
  QJsonObject next = scene_;
  next.insert(QStringLiteral("fields"), all);
  commit(next);
  return id;
}

QJsonObject SceneDocument::field(const QString& id) const {
  for (const auto& entry : fields())
    if (!id.isEmpty() && entry.toObject().value(QStringLiteral("id")).toString() == id) return entry.toObject();
  return {};
}

void SceneDocument::setFieldValue(const QString& id, const QString& key, const QJsonValue& value) {
  QJsonArray all = fields();
  for (qsizetype i = 0; i < all.size(); i++) {
    QJsonObject entry = all[i].toObject();
    if (entry.value(QStringLiteral("id")).toString() != id) continue;
    entry.insert(key, value);
    all[i] = entry;
  }
  QJsonObject next = scene_;
  next.insert(QStringLiteral("fields"), all);
  if (key == QLatin1String("default")) {
    QJsonArray bound = nodes();
    for (qsizetype i = 0; i < bound.size(); i++) {
      QJsonObject n = bound[i].toObject();
      if (n.value(QStringLiteral("field")).toString() != id) continue;
      n.insert(QStringLiteral("text"), value.toString());
      bound[i] = n;
    }
    next.insert(QStringLiteral("nodes"), bound);
  }
  commit(next);
}

void SceneDocument::setNodeField(const QString& nodeId, const QString& fieldId) {
  const int index = indexOf(nodeId);
  if (index < 0) return;
  QJsonArray allNodes = nodes(), allFields = fields();
  QJsonObject n = allNodes[index].toObject();
  if (fieldId.isEmpty()) {
    n.remove(QStringLiteral("field"));
  } else {
    bool found = false;
    for (qsizetype i = 0; i < allFields.size(); i++) {
      QJsonObject entry = allFields[i].toObject();
      if (entry.value(QStringLiteral("id")).toString() != fieldId) continue;
      found = true;
      const QString initial = entry.value(QStringLiteral("default")).toString();
      if (initial.isEmpty()) {
        entry.insert(QStringLiteral("default"), n.value(QStringLiteral("text")).toString());
        allFields[i] = entry;
      } else {
        n.insert(QStringLiteral("text"), initial);
      }
    }
    if (!found) return;  // o motor recusaria um campo que não existe
    n.insert(QStringLiteral("field"), fieldId);
  }
  allNodes[index] = n;
  QJsonObject next = scene_;
  next.insert(QStringLiteral("nodes"), allNodes);
  next.insert(QStringLiteral("fields"), allFields);
  commit(next);
}

void SceneDocument::removeField(const QString& id) {
  QJsonArray kept;
  for (const auto& entry : fields())
    if (entry.toObject().value(QStringLiteral("id")).toString() != id) kept.append(entry);
  // Os textos ligados a este campo ficam sem campo (o motor recusaria um campo que não existe).
  QJsonArray all = nodes();
  for (qsizetype i = 0; i < all.size(); i++) {
    QJsonObject n = all[i].toObject();
    if (n.value(QStringLiteral("field")).toString() != id) continue;
    n.remove(QStringLiteral("field"));
    all[i] = n;
  }
  QJsonObject next = scene_;
  next.insert(QStringLiteral("fields"), kept);
  next.insert(QStringLiteral("nodes"), all);
  commit(next);
}

void SceneDocument::setAnimation(const QString& node, const QString& segment, const QJsonObject& choice) {
  if (!isOpen()) return;
  commit(animation::withChoice(scene_, node, segment, choice));
}
