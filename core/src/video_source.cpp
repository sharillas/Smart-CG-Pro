#include <smartcg/core/video_source.h>

#include <smartcg/core/hap.h>
#include <smartcg/core/mov.h>
#include <smartcg/core/tga.h>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace smartcg {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); });
  return s;
}

bool isImageExtension(const std::string& ext) { return ext == ".png" || ext == ".tga" || ext == ".tif" || ext == ".tiff"; }

bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Ordem natural: os números dentro dos nomes comparam-se como números.
bool naturalLess(const std::string& a, const std::string& b) {
  std::size_t i = 0, j = 0;
  while (i < a.size() && j < b.size()) {
    if (isDigit(a[i]) && isDigit(b[j])) {
      std::size_t ei = i, ej = j;
      while (ei < a.size() && isDigit(a[ei])) ei++;
      while (ej < b.size() && isDigit(b[ej])) ej++;
      std::size_t si = i, sj = j;
      while (si + 1 < ei && a[si] == '0') si++;
      while (sj + 1 < ej && b[sj] == '0') sj++;
      if (ei - si != ej - sj) return ei - si < ej - sj;
      const int c = a.compare(si, ei - si, b, sj, ej - sj);
      if (c != 0) return c < 0;
      i = ei;
      j = ej;
    } else {
      if (a[i] != b[j]) return a[i] < b[j];
      i++;
      j++;
    }
  }
  return a.size() - i < b.size() - j;
}

// Num nome como "frame_0012": o que vem antes do último número.
std::string seriesPrefix(const std::string& stem) {
  std::size_t end = stem.size();
  while (end > 0 && !isDigit(stem[end - 1])) end--;
  std::size_t start = end;
  while (start > 0 && isDigit(stem[start - 1])) start--;
  return stem.substr(0, start);
}

bool onlyDigitsAfter(const std::string& stem, std::size_t from) {
  if (from >= stem.size()) return false;
  for (std::size_t i = from; i < stem.size(); i++) if (!isDigit(stem[i])) return false;
  return true;
}

std::vector<std::uint8_t> readFile(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) throw MediaError("não consigo abrir " + file.filename().string());
  return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

class HapSource : public IVideoSource {
 public:
  explicit HapSource(MovVideo mov) : mov_(std::move(mov)) {}
  int width() const override { return mov_.width(); }
  int height() const override { return mov_.height(); }
  double fps() const override { return mov_.fps(); }
  std::int64_t frameCount() const override { return mov_.frameCount(); }
  VideoFrame frame(std::int64_t index) const override {
    const std::vector<std::uint8_t> sample = mov_.readSample(index);
    VideoFrame out;
    decodeHapFrame(sample.data(), sample.size(), mov_.width(), mov_.height(), out);
    return out;
  }

 private:
  MovVideo mov_;
};

class SequenceSource : public IVideoSource {
 public:
  SequenceSource(std::vector<fs::path> files, double fps, ImageDecoder decoder) : files_(std::move(files)), fps_(fps), decoder_(std::move(decoder)) {
    const VideoFrame first = decode(0);
    width_ = first.width;
    height_ = first.height;
  }
  int width() const override { return width_; }
  int height() const override { return height_; }
  double fps() const override { return fps_; }
  std::int64_t frameCount() const override { return static_cast<std::int64_t>(files_.size()); }
  VideoFrame frame(std::int64_t index) const override {
    VideoFrame f = decode(index);
    if (f.width != width_ || f.height != height_)
      throw MediaError("o frame " + files_[static_cast<std::size_t>(index)].filename().string() + " tem outro tamanho que o primeiro");
    return f;
  }

 private:
  VideoFrame decode(std::int64_t index) const {
    if (index < 0 || index >= frameCount()) throw MediaError("a sequência não tem o frame " + std::to_string(index));
    const fs::path& file = files_[static_cast<std::size_t>(index)];
    VideoFrame out;
    if (lower(file.extension().string()) == ".tga") {
      const std::vector<std::uint8_t> bytes = readFile(file);
      return decodeTga(bytes.data(), bytes.size());
    }
    if (!decoder_ || !decoder_(file, out)) throw MediaError("não sei ler " + file.filename().string() + " neste programa");
    return out;
  }
  std::vector<fs::path> files_;
  double fps_;
  ImageDecoder decoder_;
  int width_ = 0, height_ = 0;
};

}  // namespace

std::vector<fs::path> listSequence(const fs::path& path) {
  std::error_code ec;
  const bool isFolder = fs::is_directory(path, ec);
  if (!isFolder && !fs::is_regular_file(path, ec)) throw MediaError("não encontro a sequência " + path.filename().string());
  const fs::path folder = isFolder ? path : path.parent_path();
  std::string prefix, extension;
  if (!isFolder) {
    extension = lower(path.extension().string());
    prefix = seriesPrefix(path.stem().string());
    if (!isImageExtension(extension) || !onlyDigitsAfter(path.stem().string(), prefix.size()))
      throw MediaError(path.filename().string() + " não faz parte de uma sequência de imagens numeradas (PNG, TGA ou TIFF)");
  }

  std::vector<fs::path> files;
  for (const fs::directory_entry& e : fs::directory_iterator(folder, ec)) {
    if (!e.is_regular_file(ec)) continue;
    const std::string ext = lower(e.path().extension().string());
    if (!isImageExtension(ext)) continue;
    if (!isFolder && (ext != extension || e.path().stem().string().compare(0, prefix.size(), prefix) != 0 || !onlyDigitsAfter(e.path().stem().string(), prefix.size()))) continue;
    files.push_back(e.path());
  }
  const auto byName = [](const fs::path& a, const fs::path& b) { return naturalLess(a.filename().string(), b.filename().string()); };
  std::sort(files.begin(), files.end(), byName);
  if (isFolder && !files.empty()) {  // uma pasta com várias extensões: fica a da primeira imagem
    const std::string keep = lower(files.front().extension().string());
    files.erase(std::remove_if(files.begin(), files.end(), [&](const fs::path& f) { return lower(f.extension().string()) != keep; }), files.end());
  }
  if (files.empty()) throw MediaError("a pasta " + path.filename().string() + " não tem imagens PNG, TGA ou TIFF");
  return files;
}

std::int64_t videoFrameAt(double age, double fps, std::int64_t frameCount, bool loop, bool holdLast) {
  if (frameCount < 1 || !(fps > 0) || !(age == age)) return -1;
  if (age < 0) age = 0;
  // O pequeno acrescento evita que 25 frames de 0,04 s, somados, deem 24,999999... e fiquem um frame atrasados.
  const double position = std::floor(age * fps + 1e-6);
  if (position >= 9.0e15) return loop ? 0 : (holdLast ? frameCount - 1 : -1);
  const auto index = static_cast<std::int64_t>(position);
  if (loop) return index % frameCount;
  if (index >= frameCount) return holdLast ? frameCount - 1 : -1;
  return index;
}

std::unique_ptr<IVideoSource> openVideoSource(const fs::path& path, double sequenceFps, const ImageDecoder& decoder) {
  std::error_code ec;
  if (fs::is_directory(path, ec)) return std::make_unique<SequenceSource>(listSequence(path), sequenceFps, decoder);
  const std::string ext = lower(path.extension().string());
  if (isImageExtension(ext)) return std::make_unique<SequenceSource>(listSequence(path), sequenceFps, decoder);
  if (ext != ".mov") throw MediaError("não sei tocar " + path.filename().string() + ": só .mov HAP e sequências PNG, TGA ou TIFF");
  MovVideo mov = MovVideo::open(path);
  const std::string& codec = mov.codec();
  if (codec != "Hap1" && codec != "Hap5" && codec != "HapY")
    throw MediaError(path.filename().string() + " é " + codec + ", que não se toca diretamente: importa-o para HAP (ver docs/VIDEO.md)");
  return std::make_unique<HapSource>(std::move(mov));
}

}  // namespace smartcg
