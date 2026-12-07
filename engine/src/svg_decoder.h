#pragma once

#include <smartcg/render/image_loader.h>

#include <filesystem>

namespace smartcg {

// Desenha um ficheiro SVG, com o Qt SVG, em píxeis BGRA premultiplied. `width` × `height` é o tamanho a que a
// imagem vai ser mostrada (o desenho estica-se a ele, como uma imagem de píxeis); com 0 × 0 fica com o tamanho
// que o ficheiro disser. Não usa a gráfica.
//
// O motor não tem tipos de letra carregados para o Qt: um SVG com texto é recusado, a dizer que o texto tem
// de vir convertido em contornos. Lança ImageError, com um motivo que se pode mostrar a quem edita.
ImagePixels decodeSvg(const std::filesystem::path& file, int width, int height);

}  // namespace smartcg
