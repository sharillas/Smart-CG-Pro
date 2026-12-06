#pragma once

#include <smartcg/core/monitor_frame.h>

#include <QImage>
#include <QString>
#include <QWidget>

#include <cstdint>
#include <vector>

// Lê as imagens que o motor deixa numa zona de memória partilhada (ver core/monitor_frame.h).
// O motor diz o nome da zona em /api/state ("monitors"); um motor relançado traz um nome novo.
class MonitorSource {
 public:
  MonitorSource() = default;
  ~MonitorSource();
  MonitorSource(const MonitorSource&) = delete;
  MonitorSource& operator=(const MonitorSource&) = delete;

  void open(const QString& name);  // fecha a que estava aberta; um nome vazio só fecha
  bool isOpen() const { return base_ != nullptr; }
  QString name() const { return name_; }
  // true se havia uma imagem mais recente do que a última lida: `image` fica com ela (BGRA premultiplied).
  bool read(int index, QImage& image);

 private:
  void close();
  QString name_;
  void* mapping_ = nullptr;
  const void* base_ = nullptr;
  std::size_t bytes_ = 0;
  smartcg::MonitorLayout layout_{};
  std::uint64_t frames_[8] = {};
  std::vector<std::uint8_t> scratch_;
};

// Um monitor do Studio: mostra uma imagem com alfa sobre xadrez ou preto, com as margens de segurança por cima.
class MonitorView : public QWidget {
  Q_OBJECT
 public:
  explicit MonitorView(QWidget* parent = nullptr);

  void setImage(const QImage& image);
  void clearImage();
  // Um aviso escrito por cima da imagem ("À espera do motor", "Fim do alinhamento"); vazio tira-o.
  void setMessage(const QString& message);
  QString message() const { return message_; }
  bool hasImage() const { return !image_.isNull(); }

  bool margins() const { return margins_; }
  bool checker() const { return checker_; }
  void setMargins(bool on);
  void setChecker(bool on);

  // Onde a imagem é desenhada dentro do widget (16:9 enquanto não chega nenhuma), e as duas margens da EBU R 95.
  QRect pictureRect() const;
  static QRectF actionSafe(const QRectF& picture);    // 3,5 % de cada lado
  static QRectF graphicsSafe(const QRectF& picture);  // 5 % de cada lado

  bool hasHeightForWidth() const override { return true; }
  int heightForWidth(int width) const override { return width * 9 / 16; }
  QSize sizeHint() const override { return {400, 225}; }
  QSize minimumSizeHint() const override { return {240, 135}; }

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  QImage image_;
  QString message_;
  bool margins_ = false, checker_ = true;
};
