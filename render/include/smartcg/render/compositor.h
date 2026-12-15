#pragma once

#include <smartcg/core/scene.h>
#include <smartcg/render/gpu_device.h>
#include <smartcg/render/texture.h>

#include <memory>

namespace smartcg {

class QuadDrawer;

// Onde e como se desenha um elemento, em píxeis da composição.
// O deslocamento soma-se à posição; a escala aplica-se em torno do centro do quadro.
struct Placement {
  float x, y, width, height;
  float opacity = 1;
  float offsetX = 0, offsetY = 0, scale = 1;
};

// Como se lê a cor de um frame de vídeo.
enum class VideoMode {
  Premultiplied,  // a cor já vem multiplicada pelo alfa
  Straight,       // alfa direto (HAP Alpha, DXT5): multiplica-se ao desenhar
  YCoCg,          // HAP Q: converte-se de YCoCg para RGB ao desenhar
  Opaque,         // sem alfa (HAP, DXT1)
};

// Junta as camadas num alvo de 16 bits por canal com alfa premultiplied.
// As cores entram e misturam-se no espaço de vídeo (valores com gama), como num misturador.
class Compositor {
 public:
  Compositor(GpuDevice& gpu, int width, int height);  // lança std::invalid_argument fora de 16..16384
  ~Compositor();
  Compositor(const Compositor&) = delete;
  Compositor& operator=(const Compositor&) = delete;

  int width() const { return width_; }
  int height() const { return height_; }

  void begin();  // limpa para transparente
  void drawRect(const Placement& p, Color fill, float radius);
  void drawEllipse(const Placement& p, Color fill);  // a elipse inscrita no retângulo
  // Até clearClip, só se desenha dentro deste retângulo, em píxeis da composição. begin() começa sem recorte.
  void setClip(float x, float y, float width, float height);
  void clearClip();
  void drawTexture(const Placement& p, const Texture& bgraPremultiplied);
  // Um frame de vídeo. `usedU` e `usedV` são a fração da textura que tem imagem (os blocos de 4x4 podem passar do tamanho).
  void drawVideo(const Placement& p, const Texture& frame, VideoMode mode, float usedU, float usedV);
  void end();

  ID3D11Texture2D* target() const { return target_.Get(); }
  ID3D11ShaderResourceView* result() const { return targetView_.Get(); }

 private:
  GpuDevice& gpu_;
  int width_, height_;
  std::unique_ptr<QuadDrawer> quad_;
  Microsoft::WRL::ComPtr<ID3D11Texture2D> target_;
  Microsoft::WRL::ComPtr<ID3D11RenderTargetView> targetRtv_;
  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> targetView_;
  Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
  Microsoft::WRL::ComPtr<ID3D11PixelShader> rectShader_, textureShader_, videoShader_;
};

}  // namespace smartcg
