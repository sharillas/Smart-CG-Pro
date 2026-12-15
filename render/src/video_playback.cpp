#include <smartcg/render/video_playback.h>

#include <stdexcept>

#include "win_util.h"

namespace smartcg {
namespace {

DXGI_FORMAT dxgiFormat(PixelFormat format) {
  switch (format) {
    case PixelFormat::Bgra8: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case PixelFormat::Dxt1: return DXGI_FORMAT_BC1_UNORM;
    case PixelFormat::Dxt5:
    case PixelFormat::YcocgDxt5: return DXGI_FORMAT_BC3_UNORM;
  }
  return DXGI_FORMAT_UNKNOWN;
}

// Bytes de uma linha de píxeis, ou de uma linha de blocos de 4x4 nos formatos comprimidos.
UINT rowPitch(PixelFormat format, int codedWidth) {
  switch (format) {
    case PixelFormat::Bgra8: return static_cast<UINT>(codedWidth) * 4;
    case PixelFormat::Dxt1: return static_cast<UINT>(codedWidth / 4) * 8;
    default: return static_cast<UINT>(codedWidth / 4) * 16;
  }
}

VideoMode modeOf(const VideoFrame& frame) {
  switch (frame.format) {
    case PixelFormat::YcocgDxt5: return VideoMode::YCoCg;
    case PixelFormat::Dxt1: return VideoMode::Opaque;
    default: return frame.straightAlpha ? VideoMode::Straight : VideoMode::Premultiplied;
  }
}

}  // namespace

VideoPlayback::VideoPlayback(std::unique_ptr<IVideoSource> source) : source_(std::move(source)) {
  if (!source_) throw std::invalid_argument("falta o vídeo");
}

void VideoPlayback::upload(GpuDevice& gpu, const VideoFrame& frame) {
  const bool compressed = frame.format != PixelFormat::Bgra8;
  if (frame.width < 1 || frame.height < 1 || frame.codedWidth < frame.width || frame.codedHeight < frame.height ||
      (compressed && (frame.codedWidth % 4 != 0 || frame.codedHeight % 4 != 0)) ||
      frame.data.size() < frameBytes(frame.format, frame.codedWidth, frame.codedHeight))
    throw MediaError("frame de vídeo com medidas ou dados inválidos");

  if (!texture_.tex || frame.format != format_ || frame.codedWidth != codedWidth_ || frame.codedHeight != codedHeight_) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(frame.codedWidth);
    desc.Height = static_cast<UINT>(frame.codedHeight);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = dxgiFormat(frame.format);
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    Texture fresh;
    check(gpu.device()->CreateTexture2D(&desc, nullptr, &fresh.tex), "CreateTexture2D (vídeo)");
    check(gpu.device()->CreateShaderResourceView(fresh.tex.Get(), nullptr, &fresh.srv), "CreateShaderResourceView (vídeo)");
    texture_ = std::move(fresh);
    format_ = frame.format;
    codedWidth_ = frame.codedWidth;
    codedHeight_ = frame.codedHeight;
  }
  gpu.context()->UpdateSubresource(texture_.tex.Get(), 0, nullptr, frame.data.data(), rowPitch(frame.format, frame.codedWidth), 0);
  texture_.width = frame.width;
  texture_.height = frame.height;
  mode_ = modeOf(frame);
  usedU_ = static_cast<float>(frame.width) / static_cast<float>(frame.codedWidth);
  usedV_ = static_cast<float>(frame.height) / static_cast<float>(frame.codedHeight);
}

bool VideoPlayback::show(GpuDevice& gpu, double age, bool loop, VideoEnd end) {
  const std::int64_t wanted = videoFrameAt(age, source_->fps(), source_->frameCount(), loop, end == VideoEnd::Hold);
  if (wanted < 0) return false;
  if (wanted != shown_) {
    shown_ = wanted;  // um frame estragado não se tenta de novo a cada desenho, só quando o vídeo avançar
    try {
      upload(gpu, source_->frame(wanted));
    } catch (const std::exception&) {
    }
  }
  return texture_.srv != nullptr;
}

}  // namespace smartcg
