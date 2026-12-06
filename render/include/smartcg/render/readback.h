#pragma once

#include <smartcg/render/gpu_device.h>

#include <cstdint>
#include <filesystem>
#include <vector>

namespace smartcg {

// Lê uma textura para memória como BGRA de 8 bits, linha a linha, sem mexer no alfa.
// Aceita texturas BGRA8, RGBA8 e de 16 bits em vírgula flutuante. Lança std::runtime_error.
std::vector<std::uint8_t> readBgra8(GpuDevice& gpu, ID3D11Texture2D* texture);

// Grava os píxeis tal como estão (sem converter o alfa). Cria as pastas que faltarem.
bool savePng(const std::filesystem::path& file, const std::vector<std::uint8_t>& bgra, int width, int height);

// Codifica para PNG em memória. Vazio se falhar.
std::vector<std::uint8_t> encodePng(const std::vector<std::uint8_t>& bgra, int width, int height);

// Lê um PNG tal como está (sem premultiplicar). Devolve vazio se não conseguir.
std::vector<std::uint8_t> loadPngRaw(const std::filesystem::path& file, int& width, int& height);

}  // namespace smartcg
