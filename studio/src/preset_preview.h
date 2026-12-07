#pragma once

#include <QImage>
#include <QJsonObject>
#include <QSize>

// A miniatura de uma cena, desenhada pelo Studio a partir do JSON (retângulos, elipses e texto), para quem
// escolhe um preset ver o que escolhe. É uma aproximação: o motor é que desenha a cena a valer, e os tipos
// de letra e as imagens podem sair um pouco diferentes. Os campos mostram o texto por omissão da cena.
QImage presetPreview(const QJsonObject& scene, const QSize& size);
