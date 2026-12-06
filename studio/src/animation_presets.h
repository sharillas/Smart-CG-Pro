#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

// As animações que o editor oferece. Cada nó (e a cena inteira) guarda em "editor" o que foi escolhido para a
// entrada e para a saída: {"preset":…, "duration":…, "delay":…, "ease":…, "distance":…}. É a partir daí que se
// escrevem as pistas de "segments", que é o que o motor lê.
namespace animation {

struct Preset {
  QString id;     // o que fica gravado
  QString label;  // o que se mostra
};

QList<Preset> presetsFor(const QString& segment);  // "in" ou "out"; o primeiro é sempre "none"
QList<Preset> easings();

// O que está escolhido para um nó ("*" é a cena inteira) num segmento; sem nada escolhido, {"preset":"none"}.
// Vem sempre com duration, delay, ease e distance preenchidos.
QJsonObject choiceOf(const QJsonObject& scene, const QString& node, const QString& segment);
// A cena com essa escolha guardada e as pistas refeitas.
QJsonObject withChoice(QJsonObject scene, const QString& node, const QString& segment, const QJsonObject& choice);

// A cena com "segments" escrito a partir do que está guardado em "editor". Chamar depois de qualquer alteração
// aos nós (um nó apagado leva as suas pistas).
QJsonObject withSegments(QJsonObject scene);

// Uma cena feita à mão não tem nada em "editor": lê as pistas que lá estão e guarda a escolha a que
// correspondem. O que não corresponder a nenhuma animação da lista fica como "custom", com as pistas tal e
// qual, para não se perder. Uma cena que já passou pelo editor fica como está.
QJsonObject adopted(QJsonObject scene);

}  // namespace animation
