#include <smartcg/core/scope.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace smartcg {
namespace {

struct Color {
  float b, g, r;
};

constexpr Color kBackground{0x14, 0x12, 0x10};
constexpr Color kGraticule{0x46, 0x42, 0x3E};

void put(std::vector<std::uint8_t>& image, int w, int x, int y, Color c) {
  std::uint8_t* p = &image[(static_cast<std::size_t>(y) * w + x) * 4];
  p[0] = static_cast<std::uint8_t>(std::clamp(c.b, 0.0f, 255.0f));
  p[1] = static_cast<std::uint8_t>(std::clamp(c.g, 0.0f, 255.0f));
  p[2] = static_cast<std::uint8_t>(std::clamp(c.r, 0.0f, 255.0f));
  p[3] = 255;
}

std::vector<std::uint8_t> background(int w, int h) {
  std::vector<std::uint8_t> image(static_cast<std::size_t>(w) * h * 4);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) put(image, w, x, y, kBackground);
  return image;
}

// A mistura da cor do traço, por brilho de 0 a 1, sobre o que já lá está (soma, sem passar do máximo).
void addTrace(std::vector<std::uint8_t>& image, int w, int x, int y, Color color, float brightness) {
  std::uint8_t* p = &image[(static_cast<std::size_t>(y) * w + x) * 4];
  p[0] = static_cast<std::uint8_t>(std::min(255.0f, p[0] + color.b * brightness));
  p[1] = static_cast<std::uint8_t>(std::min(255.0f, p[1] + color.g * brightness));
  p[2] = static_cast<std::uint8_t>(std::min(255.0f, p[2] + color.r * brightness));
}

float luma(float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; }

// Uma forma de onda de uma só grandeza por píxel (luma ou um canal), num painel [x0, x0+panelW) da imagem.
template <typename Value>
void traces(std::vector<std::uint8_t>& image, int outW, int outH, const std::uint8_t* bgra, int w, int h, int x0, int panelW, Color color,
            Value value) {
  std::vector<float> counts(static_cast<std::size_t>(panelW) * outH, 0.0f);
  for (int y = 0; y < h; y++) {
    const std::uint8_t* row = bgra + static_cast<std::size_t>(y) * w * 4;
    for (int x = 0; x < w; x++) {
      const float v = std::clamp(value(row[x * 4 + 2] / 255.0f, row[x * 4 + 1] / 255.0f, row[x * 4] / 255.0f), 0.0f, 1.0f);
      const int cx = std::min(panelW - 1, static_cast<int>(static_cast<long long>(x) * panelW / w));
      const int cy = std::min(outH - 1, static_cast<int>(std::lround((1.0f - v) * (outH - 1))));
      counts[static_cast<std::size_t>(cy) * panelW + cx] += 1.0f;
    }
  }
  // Quantos píxeis do frame cabem em média numa célula: a escala do brilho não depende do tamanho do quadro.
  const float perCell = std::max(1.0f, static_cast<float>(w) * h / (static_cast<float>(panelW) * outH));
  for (int y = 0; y < outH; y++)
    for (int x = 0; x < panelW; x++) {
      const float n = counts[static_cast<std::size_t>(y) * panelW + x];
      if (n > 0.0f) addTrace(image, outW, x0 + x, y, color, 1.0f - std::exp(-n / (perCell * 1.5f)));
    }
}

void horizontalScale(std::vector<std::uint8_t>& image, int outW, int outH, int x0, int panelW) {
  for (int step = 0; step <= 4; step++) {
    const int y = std::min(outH - 1, static_cast<int>(std::lround(step / 4.0 * (outH - 1))));
    for (int x = x0; x < x0 + panelW; x++) put(image, outW, x, y, kGraticule);
  }
}

}  // namespace

ScopeMode scopeModeFromName(std::string_view name) {
  if (name == "waveform") return ScopeMode::Waveform;
  if (name == "parade") return ScopeMode::Parade;
  if (name == "vector") return ScopeMode::Vector;
  throw std::invalid_argument("osciloscópio desconhecido \"" + std::string(name) + "\": use waveform, parade ou vector");
}

std::string_view nameOf(ScopeMode mode) {
  switch (mode) {
    case ScopeMode::Waveform:
      return "waveform";
    case ScopeMode::Parade:
      return "parade";
    case ScopeMode::Vector:
      return "vector";
  }
  return "waveform";
}

std::vector<std::uint8_t> renderScope(const std::uint8_t* bgra, int width, int height, ScopeMode mode, int outWidth, int outHeight) {
  outWidth = std::max(outWidth, 3);
  outHeight = std::max(outHeight, 3);
  std::vector<std::uint8_t> image = background(outWidth, outHeight);
  const bool hasFrame = bgra && width > 0 && height > 0;

  if (mode == ScopeMode::Waveform) {
    horizontalScale(image, outWidth, outHeight, 0, outWidth);
    if (hasFrame)
      traces(image, outWidth, outHeight, bgra, width, height, 0, outWidth, Color{0x6F, 0xE0, 0x3F}, [](float r, float g, float b) { return luma(r, g, b); });
  } else if (mode == ScopeMode::Parade) {
    const int panel = outWidth / 3;
    const Color colors[3] = {{0x50, 0x50, 0xFF}, {0x50, 0xFF, 0x50}, {0xFF, 0x70, 0x50}};  // BGR: vermelho, verde, azul
    for (int i = 0; i < 3; i++) {
      const int x0 = i * panel, w = i == 2 ? outWidth - 2 * panel : panel;
      horizontalScale(image, outWidth, outHeight, x0, w);
      if (!hasFrame) continue;
      traces(image, outWidth, outHeight, bgra, width, height, x0, w, colors[i], [i](float r, float g, float b) { return i == 0 ? r : i == 1 ? g : b; });
    }
  } else {
    const int size = std::min(outWidth, outHeight);
    const float cx = outWidth * 0.5f, cy = outHeight * 0.5f, radius = size * 0.45f;
    // A escala: uma cruz e dois círculos (50 % e 100 % do raio).
    for (int y = 0; y < outHeight; y++)
      for (int x = 0; x < outWidth; x++) {
        const float dx = x - cx, dy = y - cy, d = std::sqrt(dx * dx + dy * dy);
        const bool ring = std::fabs(d - radius) < 0.7f || std::fabs(d - radius * 0.5f) < 0.7f;
        const bool cross = (std::fabs(dx) < 0.5f || std::fabs(dy) < 0.5f) && d < radius;
        if (ring || cross) put(image, outWidth, x, y, kGraticule);
      }
    if (hasFrame) {
      std::vector<float> counts(static_cast<std::size_t>(outWidth) * outHeight, 0.0f);
      for (int y = 0; y < height; y++) {
        const std::uint8_t* row = bgra + static_cast<std::size_t>(y) * width * 4;
        for (int x = 0; x < width; x++) {
          const float r = row[x * 4 + 2] / 255.0f, g = row[x * 4 + 1] / 255.0f, b = row[x * 4] / 255.0f;
          const float yy = luma(r, g, b), cb = (b - yy) / 1.8556f, cr = (r - yy) / 1.5748f;  // de -0,5 a 0,5
          const int px = static_cast<int>(std::lround(cx + cb * 2.0f * radius)), py = static_cast<int>(std::lround(cy - cr * 2.0f * radius));
          if (px >= 0 && px < outWidth && py >= 0 && py < outHeight) counts[static_cast<std::size_t>(py) * outWidth + px] += 1.0f;
        }
      }
      const float perCell = std::max(1.0f, static_cast<float>(width) * height / (static_cast<float>(outWidth) * outHeight) * 4.0f);
      for (int y = 0; y < outHeight; y++)
        for (int x = 0; x < outWidth; x++) {
          const float n = counts[static_cast<std::size_t>(y) * outWidth + x];
          if (n > 0.0f) addTrace(image, outWidth, x, y, Color{0xFF, 0xF0, 0xE0}, 1.0f - std::exp(-n / perCell));
        }
    }
  }
  return image;
}

}  // namespace smartcg
