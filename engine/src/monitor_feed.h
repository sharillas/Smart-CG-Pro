#pragma once

#include <smartcg/render/gpu_device.h>
#include <smartcg/render/output_pass.h>

#include <array>
#include <string>

namespace smartcg {

// As imagens que o Studio mostra nos monitores, numa zona de memória partilhada (ver core/monitor_frame.h):
// a 0 é o Programa, a 1 a Antevisão e a 2 o palco do editor, reduzidas e em BGRA premultiplied, com alfa.
// Tudo é criado no construtor. capture e collect usam-se só do fio de render: não esperam pela gráfica
// (desenha-se num frame e lê-se num dos seguintes) e não alocam memória.
class MonitorFeed {
 public:
  static constexpr int kImages = 3;
  static constexpr int kMaxWidth = 960;

  MonitorFeed(GpuDevice& gpu, int compositionWidth, int compositionHeight);
  ~MonitorFeed();
  MonitorFeed(const MonitorFeed&) = delete;
  MonitorFeed& operator=(const MonitorFeed&) = delete;

  // O nome da zona, para outro processo a abrir. Vazio se não foi possível criá-la: o resto não faz nada.
  const std::string& name() const { return name_; }
  int width() const { return width_; }
  int height() const { return height_; }

  bool busy(int index) const { return images_[static_cast<std::size_t>(index)].copying; }
  // Desenha `composite` na imagem `index` e pede a cópia; ignorado enquanto a anterior não tiver sido lida.
  // Com `background` (o vídeo de uma entrada SDI) o grafismo vai por cima dele e a imagem sai opaca.
  void capture(int index, ID3D11ShaderResourceView* composite, ID3D11ShaderResourceView* background = nullptr);
  // Passa para a zona as imagens cuja cópia já acabou.
  void collect();

 private:
  struct Image {
    Microsoft::WRL::ComPtr<ID3D11Texture2D> target, staging;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> view;
    bool copying = false;
  };

  GpuDevice& gpu_;
  OutputPass pass_;
  int width_ = 0, height_ = 0;
  std::string name_;
  void* mapping_ = nullptr;  // HANDLE
  void* base_ = nullptr;
  std::array<Image, kImages> images_;
};

}  // namespace smartcg
