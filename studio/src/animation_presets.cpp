#include "animation_presets.h"

#include <QMap>
#include <QtMath>

namespace animation {

namespace {

const double kDefaultDuration = 0.4, kDefaultDistance = 80, kMinDuration = 0.02;

QJsonObject key(double t, double v, const QString& ease = QString()) {
  QJsonObject k{{"t", t}, {"v", v}};
  if (!ease.isEmpty()) k.insert(QStringLiteral("ease"), ease);
  return k;
}

QJsonObject track(const QString& node, const char* property, double from, double to, double delay, double duration, const QString& ease) {
  return {{"node", node}, {"property", QString::fromLatin1(property)}, {"keys", QJsonArray{key(delay, from), key(delay + duration, to, ease)}}};
}

// O que uma escolha faz: que propriedade anima e de que valor para que valor. `hidden` é o valor com o nó
// fora de vista e `shown` o valor em permanência; na entrada vai de hidden para shown, na saída ao contrário.
struct Motion {
  const char* property;
  double hidden, shown;
  bool fades;  // os deslizes também aparecem e desaparecem
};

bool motionOf(const QString& preset, double distance, Motion& motion) {
  if (preset == QLatin1String("fade")) motion = {"opacity", 0, 1, false};
  else if (preset == QLatin1String("from-bottom") || preset == QLatin1String("to-bottom")) motion = {"offsetY", distance, 0, true};
  else if (preset == QLatin1String("from-top") || preset == QLatin1String("to-top")) motion = {"offsetY", -distance, 0, true};
  else if (preset == QLatin1String("from-left") || preset == QLatin1String("to-left")) motion = {"offsetX", -distance, 0, true};
  else if (preset == QLatin1String("from-right") || preset == QLatin1String("to-right")) motion = {"offsetX", distance, 0, true};
  else if (preset == QLatin1String("reveal-from-left") || preset == QLatin1String("hide-to-left")) motion = {"clipRight", 1, 0, false};
  else if (preset == QLatin1String("reveal-from-right") || preset == QLatin1String("hide-to-right")) motion = {"clipLeft", 1, 0, false};
  else if (preset == QLatin1String("reveal-from-top") || preset == QLatin1String("hide-to-top")) motion = {"clipBottom", 1, 0, false};
  else if (preset == QLatin1String("reveal-from-bottom") || preset == QLatin1String("hide-to-bottom")) motion = {"clipTop", 1, 0, false};
  else return false;
  return true;
}

// Onde a escolha de um nó fica guardada: em scene.editor para "*", em node.editor para os outros.
QJsonObject storedChoice(const QJsonObject& scene, const QString& node, const QString& segment) {
  if (node == QLatin1String("*")) return scene.value(QStringLiteral("editor")).toObject().value(segment).toObject();
  for (const auto& entry : scene.value(QStringLiteral("nodes")).toArray())
    if (entry.toObject().value(QStringLiteral("id")).toString() == node) return entry.toObject().value(QStringLiteral("editor")).toObject().value(segment).toObject();
  return {};
}

QJsonObject completed(QJsonObject choice) {
  if (choice.value(QStringLiteral("preset")).toString().isEmpty()) choice.insert(QStringLiteral("preset"), QStringLiteral("none"));
  if (!choice.value(QStringLiteral("duration")).isDouble()) choice.insert(QStringLiteral("duration"), kDefaultDuration);
  if (!choice.value(QStringLiteral("delay")).isDouble()) choice.insert(QStringLiteral("delay"), 0.0);
  if (!choice.value(QStringLiteral("distance")).isDouble()) choice.insert(QStringLiteral("distance"), kDefaultDistance);
  if (choice.value(QStringLiteral("ease")).toString().isEmpty()) choice.insert(QStringLiteral("ease"), QStringLiteral("easeOut"));
  return choice;
}

// As pistas de uma escolha, e até quando duram.
void appendTracks(const QString& node, const QString& segment, const QJsonObject& stored, QJsonArray& tracks, double& end) {
  const QJsonObject choice = completed(stored);
  const QString preset = choice.value(QStringLiteral("preset")).toString();
  if (preset == QLatin1String("custom")) {
    // Pistas escritas à mão: seguem tal e qual.
    for (const auto& entry : choice.value(QStringLiteral("tracks")).toArray()) {
      tracks.append(entry);
      for (const auto& k : entry.toObject().value(QStringLiteral("keys")).toArray()) end = qMax(end, k.toObject().value(QStringLiteral("t")).toDouble());
    }
    return;
  }
  const double duration = qMax(kMinDuration, choice.value(QStringLiteral("duration")).toDouble());
  const double delay = qMax(0.0, choice.value(QStringLiteral("delay")).toDouble());
  const QString ease = choice.value(QStringLiteral("ease")).toString();
  Motion motion{};
  if (!motionOf(preset, qAbs(choice.value(QStringLiteral("distance")).toDouble()), motion)) return;
  const bool entering = segment == QLatin1String("in");
  tracks.append(track(node, motion.property, entering ? motion.hidden : motion.shown, entering ? motion.shown : motion.hidden, delay, duration, ease));
  if (motion.fades) tracks.append(track(node, "opacity", entering ? 0 : 1, entering ? 1 : 0, delay, duration, ease));
  end = qMax(end, delay + duration);
}

QJsonObject segmentFor(const QJsonObject& scene, const QString& segment) {
  QJsonArray tracks;
  double end = 0;
  appendTracks(QStringLiteral("*"), segment, storedChoice(scene, QStringLiteral("*"), segment), tracks, end);
  for (const auto& entry : scene.value(QStringLiteral("nodes")).toArray()) {
    const QJsonObject node = entry.toObject();
    appendTracks(node.value(QStringLiteral("id")).toString(), segment, node.value(QStringLiteral("editor")).toObject().value(segment).toObject(), tracks, end);
  }
  return {{"duration", end}, {"tracks", tracks}};
}

// As duas chaves de uma pista simples (uma ida de um valor a outro); false se a pista for de outra forma.
bool twoKeys(const QJsonObject& t, double& from, double& to, double& start, double& finish, QString& ease) {
  const QJsonArray keys = t.value(QStringLiteral("keys")).toArray();
  if (keys.size() != 2) return false;
  from = keys[0].toObject().value(QStringLiteral("v")).toDouble();
  to = keys[1].toObject().value(QStringLiteral("v")).toDouble();
  start = keys[0].toObject().value(QStringLiteral("t")).toDouble();
  finish = keys[1].toObject().value(QStringLiteral("t")).toDouble();
  ease = keys[1].toObject().value(QStringLiteral("ease")).toString(QStringLiteral("linear"));
  return finish > start;
}

// A escolha da lista a que as pistas de um nó correspondem; "custom" se não corresponderem a nenhuma.
QJsonObject recognise(const QJsonArray& nodeTracks, const QString& segment) {
  if (nodeTracks.isEmpty()) return {};
  const bool entering = segment == QLatin1String("in");
  const QJsonObject custom{{"preset", "custom"}, {"tracks", nodeTracks}};
  QJsonObject fade, move;
  for (const auto& entry : nodeTracks) {
    const QJsonObject t = entry.toObject();
    (t.value(QStringLiteral("property")).toString() == QLatin1String("opacity") ? fade : move) = t;
  }
  if (nodeTracks.size() > 2 || (nodeTracks.size() == 2 && (fade.isEmpty() || move.isEmpty()))) return custom;

  double from = 0, to = 0, start = 0, finish = 0;
  QString ease;
  if (!fade.isEmpty()) {
    if (!twoKeys(fade, from, to, start, finish, ease) || !qFuzzyCompare(1.0 + from, 1.0 + (entering ? 0 : 1)) || !qFuzzyCompare(1.0 + to, 1.0 + (entering ? 1 : 0))) return custom;
    if (move.isEmpty()) return {{"preset", "fade"}, {"duration", finish - start}, {"delay", start}, {"ease", ease}};
  }
  double moveFrom = 0, moveTo = 0, moveStart = 0, moveFinish = 0;
  QString moveEase;
  if (!twoKeys(move, moveFrom, moveTo, moveStart, moveFinish, moveEase)) return custom;
  if (!fade.isEmpty() && (!qFuzzyCompare(1.0 + start, 1.0 + moveStart) || !qFuzzyCompare(1.0 + finish, 1.0 + moveFinish))) return custom;
  const QString property = move.value(QStringLiteral("property")).toString();
  const double hidden = entering ? moveFrom : moveTo, shown = entering ? moveTo : moveFrom;
  if (!qFuzzyIsNull(shown)) return custom;
  QString preset;
  if (property == QLatin1String("offsetY") && !fade.isEmpty()) preset = QLatin1String(hidden > 0 ? (entering ? "from-bottom" : "to-bottom") : (entering ? "from-top" : "to-top"));
  else if (property == QLatin1String("offsetX") && !fade.isEmpty()) preset = QLatin1String(hidden > 0 ? (entering ? "from-right" : "to-right") : (entering ? "from-left" : "to-left"));
  else if (fade.isEmpty() && qFuzzyCompare(hidden, 1.0)) {
    if (property == QLatin1String("clipRight")) preset = QLatin1String(entering ? "reveal-from-left" : "hide-to-left");
    else if (property == QLatin1String("clipLeft")) preset = QLatin1String(entering ? "reveal-from-right" : "hide-to-right");
    else if (property == QLatin1String("clipBottom")) preset = QLatin1String(entering ? "reveal-from-top" : "hide-to-top");
    else if (property == QLatin1String("clipTop")) preset = QLatin1String(entering ? "reveal-from-bottom" : "hide-to-bottom");
  }
  if (preset.isEmpty() || qFuzzyIsNull(hidden)) return custom;
  return {{"preset", preset}, {"duration", moveFinish - moveStart}, {"delay", moveStart}, {"ease", moveEase}, {"distance", qAbs(hidden)}};
}

}  // namespace

QList<Preset> presetsFor(const QString& segment) {
  if (segment == QLatin1String("in"))
    return {{QStringLiteral("none"), QStringLiteral("Nenhuma")},
            {QStringLiteral("fade"), QStringLiteral("Aparecer")},
            {QStringLiteral("from-bottom"), QStringLiteral("Deslizar de baixo")},
            {QStringLiteral("from-top"), QStringLiteral("Deslizar de cima")},
            {QStringLiteral("from-left"), QStringLiteral("Deslizar da esquerda")},
            {QStringLiteral("from-right"), QStringLiteral("Deslizar da direita")},
            {QStringLiteral("reveal-from-left"), QStringLiteral("Revelar da esquerda")},
            {QStringLiteral("reveal-from-right"), QStringLiteral("Revelar da direita")},
            {QStringLiteral("reveal-from-top"), QStringLiteral("Revelar de cima")},
            {QStringLiteral("reveal-from-bottom"), QStringLiteral("Revelar de baixo")}};
  return {{QStringLiteral("none"), QStringLiteral("Nenhuma")},
          {QStringLiteral("fade"), QStringLiteral("Desaparecer")},
          {QStringLiteral("to-bottom"), QStringLiteral("Deslizar para baixo")},
          {QStringLiteral("to-top"), QStringLiteral("Deslizar para cima")},
          {QStringLiteral("to-left"), QStringLiteral("Deslizar para a esquerda")},
          {QStringLiteral("to-right"), QStringLiteral("Deslizar para a direita")},
          {QStringLiteral("hide-to-left"), QStringLiteral("Recolher para a esquerda")},
          {QStringLiteral("hide-to-right"), QStringLiteral("Recolher para a direita")},
          {QStringLiteral("hide-to-top"), QStringLiteral("Recolher para cima")},
          {QStringLiteral("hide-to-bottom"), QStringLiteral("Recolher para baixo")}};
}

QList<Preset> easings() {
  return {{QStringLiteral("easeOut"), QStringLiteral("Trava ao chegar")},
          {QStringLiteral("easeIn"), QStringLiteral("Arranca devagar")},
          {QStringLiteral("easeInOut"), QStringLiteral("Suave nas duas pontas")},
          {QStringLiteral("linear"), QStringLiteral("Velocidade constante")}};
}

QJsonObject choiceOf(const QJsonObject& scene, const QString& node, const QString& segment) { return completed(storedChoice(scene, node, segment)); }

QJsonObject withChoice(QJsonObject scene, const QString& node, const QString& segment, const QJsonObject& choice) {
  if (node == QLatin1String("*")) {
    QJsonObject editor = scene.value(QStringLiteral("editor")).toObject();
    editor.insert(segment, choice);
    scene.insert(QStringLiteral("editor"), editor);
  } else {
    QJsonArray nodes = scene.value(QStringLiteral("nodes")).toArray();
    for (qsizetype i = 0; i < nodes.size(); i++) {
      QJsonObject n = nodes[i].toObject();
      if (n.value(QStringLiteral("id")).toString() != node) continue;
      QJsonObject editor = n.value(QStringLiteral("editor")).toObject();
      editor.insert(segment, choice);
      n.insert(QStringLiteral("editor"), editor);
      nodes[i] = n;
    }
    scene.insert(QStringLiteral("nodes"), nodes);
  }
  return withSegments(scene);
}

QJsonObject withSegments(QJsonObject scene) {
  // O ciclo (segments.loop) não vem das escolhas do editor: quem o escreveu à mão (ou numa biblioteca) tem-no de volta.
  const QJsonValue loop = scene.value(QStringLiteral("segments")).toObject().value(QStringLiteral("loop"));
  QJsonObject segments{{"in", segmentFor(scene, QStringLiteral("in"))}, {"out", segmentFor(scene, QStringLiteral("out"))}};
  if (loop.isObject()) segments.insert(QStringLiteral("loop"), loop);
  scene.insert(QStringLiteral("segments"), segments);
  return scene;
}

QJsonObject adopted(QJsonObject scene) {
  // Já passou pelo editor? Então o que lá está guardado é o que vale.
  bool known = scene.value(QStringLiteral("editor")).toObject().contains(QStringLiteral("in")) || scene.value(QStringLiteral("editor")).toObject().contains(QStringLiteral("out"));
  for (const auto& entry : scene.value(QStringLiteral("nodes")).toArray()) known = known || entry.toObject().contains(QStringLiteral("editor"));
  if (known) return scene;

  for (const QString& segment : {QStringLiteral("in"), QStringLiteral("out")}) {
    // As pistas de cada nó ("*" incluído), pela ordem em que estão.
    QMap<QString, QJsonArray> byNode;
    for (const auto& entry : scene.value(QStringLiteral("segments")).toObject().value(segment).toObject().value(QStringLiteral("tracks")).toArray())
      byNode[entry.toObject().value(QStringLiteral("node")).toString()].append(entry);
    for (auto it = byNode.begin(); it != byNode.end(); ++it) {
      const QJsonObject choice = recognise(it.value(), segment);
      if (choice.isEmpty()) continue;
      if (it.key() == QLatin1String("*")) {
        QJsonObject editor = scene.value(QStringLiteral("editor")).toObject();
        editor.insert(segment, choice);
        scene.insert(QStringLiteral("editor"), editor);
        continue;
      }
      QJsonArray nodes = scene.value(QStringLiteral("nodes")).toArray();
      for (qsizetype i = 0; i < nodes.size(); i++) {
        QJsonObject n = nodes[i].toObject();
        if (n.value(QStringLiteral("id")).toString() != it.key()) continue;
        QJsonObject editor = n.value(QStringLiteral("editor")).toObject();
        editor.insert(segment, choice);
        n.insert(QStringLiteral("editor"), editor);
        nodes[i] = n;
      }
      scene.insert(QStringLiteral("nodes"), nodes);
    }
  }
  return scene;
}

}  // namespace animation
