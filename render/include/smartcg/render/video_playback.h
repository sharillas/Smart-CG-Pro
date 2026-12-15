#pragma once

#include <smartcg/core/scene.h>
#include <smartcg/core/video_source.h>
#include <smartcg/render/compositor.h>
#include <smartcg/render/gpu_device.h>
#include <smartcg/render/texture.h>

#include <cstdint>
#include <memory>

namespace smartcg {

// Um vídeo aberto e o frame que está na placa gráfica. Fica no PreparedLayer e é partilhado entre versões da mesma
// cena; só o fio de render lhe mexe (show), por isso não tem trancas.
class VideoPlayback {
 public:
  explicit VideoPlayback(std::unique_ptr<IVideoSource> source);

  int width() const { return source_->width(); }
  int height() const { return source_->height(); }
  double fps() const { return source_->fps(); }

  // Põe na placa o frame que cabe a `age` segundos (o tempo da camada; ver videoFrameAt) e diz se há algo a desenhar:
  // falso no fim de um vídeo sem loop que desaparece, ou se nunca se leu nenhum frame. Um frame ilegível não
  // deixa o desenho em branco: fica o último que se leu. Nunca lança.
  bool show(GpuDevice& gpu, double age, bool loop, VideoEnd end);

  const Texture& texture() const { return texture_; }
  VideoMode mode() const { return mode_; }
  float usedU() const { return usedU_; }
  float usedV() const { return usedV_; }

 private:
  void upload(GpuDevice& gpu, const VideoFrame& frame);

  std::unique_ptr<IVideoSource> source_;
  Texture texture_;
  VideoMode mode_ = VideoMode::Opaque;
  float usedU_ = 1, usedV_ = 1;
  PixelFormat format_ = PixelFormat::Bgra8;
  int codedWidth_ = 0, codedHeight_ = 0;
  std::int64_t shown_ = -1;  // o frame que se tentou mostrar por último
};

}  // namespace smartcg
