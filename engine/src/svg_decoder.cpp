#include "svg_decoder.h"

#include <QByteArray>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QString>
#include <QSvgRenderer>
#include <QXmlStreamReader>

#include <cstring>

namespace smartcg {

namespace {

constexpr qint64 kMaxFileBytes = 64 * 1024 * 1024;
constexpr int kMaxSide = 16384;
constexpr qint64 kMaxPixels = 100'000'000;  // 8K são 33 milhões; 100 milhões são 400 MB de BGRA

}  // namespace

ImagePixels decodeSvg(const std::filesystem::path& file, int width, int height) {
  const std::string name = QString::fromStdWString(file.filename().wstring()).toStdString();
  QFile source(QString::fromStdWString(file.wstring()));
  if (!source.open(QIODevice::ReadOnly)) throw ImageError("não encontro a imagem " + name);
  if (source.size() > kMaxFileBytes) throw ImageError("o SVG " + name + " é grande demais");
  const QByteArray data = source.readAll();

  // Texto: o Qt precisaria dos tipos de letra do sistema, que o motor não carrega. Diz-se já, com clareza.
  QXmlStreamReader xml(data);
  while (!xml.atEnd()) {
    if (xml.readNext() != QXmlStreamReader::StartElement) continue;
    const QStringView element = xml.name();
    if (element == u"text" || element == u"tspan" || element == u"textPath" || element == u"textArea" || element == u"tref")
      throw ImageError("o SVG " + name + " tem texto: converta o texto em contornos antes de o exportar");
  }
  if (xml.hasError()) throw ImageError("o SVG " + name + " não se consegue ler: " + xml.errorString().toStdString());

  QSvgRenderer renderer(data);
  if (!renderer.isValid()) throw ImageError("o SVG " + name + " não se consegue ler");
  QSize size(width, height);
  if (width <= 0 || height <= 0) size = renderer.defaultSize();
  if (size.width() <= 0 || size.height() <= 0) throw ImageError("o SVG " + name + " não diz que tamanho tem");
  if (size.width() > kMaxSide || size.height() > kMaxSide) throw ImageError("o SVG " + name + " passa de 16384 px de lado");

  if (static_cast<qint64>(size.width()) * size.height() > kMaxPixels) throw ImageError("o SVG " + name + " pedia píxeis demais: é grande demais para desenhar");
  QImage image(size, QImage::Format_ARGB32_Premultiplied);
  if (image.isNull()) throw ImageError("não há memória para desenhar o SVG " + name);
  image.fill(Qt::transparent);
  {
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    renderer.render(&painter);  // estica o desenho à imagem inteira
  }

  // ARGB32 premultiplied, numa máquina little-endian, são bytes B, G, R, A: o que o render espera.
  ImagePixels pixels;
  pixels.width = size.width();
  pixels.height = size.height();
  const std::size_t stride = static_cast<std::size_t>(pixels.width) * 4;
  pixels.bgra.resize(stride * static_cast<std::size_t>(pixels.height));
  for (int y = 0; y < pixels.height; y++) std::memcpy(pixels.bgra.data() + stride * static_cast<std::size_t>(y), image.constScanLine(y), stride);
  return pixels;
}

}  // namespace smartcg
