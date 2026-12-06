#pragma once

#include <smartcg/render/gpu_device.h>
#include <smartcg/render/texture.h>

#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace smartcg {

struct ImageError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// Uma imagem descodificada: BGRA premultiplied, linha a linha.
struct ImagePixels {
  std::vector<std::uint8_t> bgra;
  int width = 0, height = 0;
};

// Abre PNG, JPG, BMP ou TIFF (via WIC). Não usa a gráfica: serve para validar uma cena noutro fio.
// Lança ImageError se o ficheiro não existir, não for uma imagem ou passar de 16384 px de lado.
ImagePixels decodeImage(const std::filesystem::path& file);

// Abre a imagem e põe-na numa textura BGRA premultiplied. Lança ImageError.
Texture loadImage(GpuDevice& gpu, const std::filesystem::path& file);

}  // namespace smartcg
