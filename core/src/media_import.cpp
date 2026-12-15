#include <smartcg/core/media_import.h>

#include <smartcg/core/mov.h>

#include <algorithm>
#include <system_error>

namespace smartcg {
namespace fs = std::filesystem;

namespace {

// O caminho em UTF-8, que é como o resto do programa (e o JSON) fala; `.string()` no Windows daria a página de códigos.
std::string utf8(const fs::path& path) {
  const auto text = path.u8string();
  return std::string(text.begin(), text.end());
}

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c); });
  return text;
}

bool isVideoExtension(const std::string& ext) {
  static const char* const known[] = {".mov", ".mp4", ".m4v", ".mkv", ".avi", ".mxf", ".webm", ".wmv", ".mpg", ".mpeg", ".gif"};
  return std::any_of(std::begin(known), std::end(known), [&](const char* k) { return ext == k; });
}

// Do que o ffmpeg escreveu, as últimas linhas com texto: é onde está a razão do erro.
std::string tail(const std::string& text) {
  std::vector<std::string> lines;
  std::string line;
  for (const char c : text + "\n") {
    if (c == '\n' || c == '\r') {
      if (!line.empty()) lines.push_back(line);
      line.clear();
    } else {
      line += c;
    }
  }
  std::string out;
  for (std::size_t i = lines.size() > 3 ? lines.size() - 3 : 0; i < lines.size(); i++) out += (out.empty() ? "" : " | ") + lines[i];
  return out.size() > 400 ? out.substr(out.size() - 400) : out;
}

}  // namespace

std::string importName(const fs::path& input) {
  std::string stem = utf8(input.stem());
  for (char& c : stem) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    if (!ok) c = '_';
  }
  const bool useful = std::any_of(stem.begin(), stem.end(), [](char c) { return c != '_'; });
  return useful ? stem : "video";
}

std::vector<std::string> hapImportArguments(const fs::path& input, const fs::path& output) {
  return {"-y",        "-hide_banner", "-loglevel", "error",   "-i",     utf8(input),  "-an",
          "-c:v",      "hap",          "-format",   "hap_alpha", "-compressor", "snappy", "-chunks", "4",
          "-pix_fmt",  "rgba",         utf8(output)};
}

bool playsAsIs(const fs::path& file) {
  std::error_code ec;
  if (fs::is_directory(file, ec)) return true;  // uma pasta de imagens
  const std::string ext = lower(utf8(file.extension()));
  if (ext == ".png" || ext == ".tga" || ext == ".tif" || ext == ".tiff") return true;
  if (ext != ".mov") {
    if (!fs::exists(file, ec)) throw MediaError("o ficheiro não existe: " + utf8(file.filename()));
    return false;
  }
  const std::string codec = MovVideo::open(file).codec();
  return codec.size() == 4 && codec.compare(0, 3, "Hap") == 0;
}

const char* importStateName(ImportState state) {
  switch (state) {
    case ImportState::Queued: return "fila";
    case ImportState::Running: return "a converter";
    case ImportState::Done: return "pronto";
    case ImportState::Failed: return "falhou";
  }
  return "falhou";
}

MediaImporter::MediaImporter(Runner runner, std::function<bool()> available, std::function<void()> onStop)
    : runner_(std::move(runner)), available_(std::move(available)), onStop_(std::move(onStop)) {
  worker_ = std::thread([this] { work(); });
}

MediaImporter::~MediaImporter() {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    stop_ = true;
  }
  if (onStop_) onStop_();
  wake_.notify_all();
  worker_.join();
}

int MediaImporter::submit(const std::string& scene, const fs::path& sceneDir, const fs::path& input) {
  std::error_code ec;
  if (!fs::is_regular_file(input, ec)) throw MediaError("o ficheiro não existe: " + utf8(input));
  if (!isVideoExtension(lower(utf8(input.extension()))))
    throw MediaError("não sei importar " + utf8(input.filename()) + ": só vídeos (.mov, .mp4, .mkv, .avi, .mxf, .webm...)");
  if (!available_ || !available_())
    throw MediaError("não encontro o ffmpeg.exe: tem de estar ao lado do motor ou no PATH (o instalador traz um)");
  int id = 0;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    id = nextId_++;
    ImportJob job;
    job.id = id;
    job.scene = scene;
    job.input = utf8(input);
    jobs_.push_back(job);
    if (jobs_.size() > 50) jobs_.erase(jobs_.begin());
    queue_.push_back({id, sceneDir, input});
  }
  wake_.notify_one();
  return id;
}

std::vector<ImportJob> MediaImporter::jobs() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return jobs_;
}

void MediaImporter::work() {
  for (;;) {
    Pending next;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
      if (stop_) return;
      next = std::move(queue_.front());
      queue_.pop_front();
    }
    const auto update = [&](ImportState state, const std::string& output, const std::string& message) {
      const std::lock_guard<std::mutex> lock(mutex_);
      for (ImportJob& job : jobs_)
        if (job.id == next.id) {
          job.state = state;
          job.output = output;
          job.message = message;
        }
    };
    update(ImportState::Running, "", "");
    try {
      const fs::path mediaDir = next.sceneDir / "media";
      std::error_code ec;
      fs::create_directories(mediaDir, ec);
      if (ec) throw MediaError("não consegui criar a pasta media da cena");
      // Um nome que já exista não se apaga: o seguinte fica com -2, -3...
      const std::string base = importName(next.input);
      std::string name = base;
      for (int n = 2; fs::exists(mediaDir / (name + ".mov"), ec); n++) name = base + "-" + std::to_string(n);
      const fs::path output = mediaDir / (name + ".mov");
      std::string log;
      const int code = runner_(hapImportArguments(next.input, output), log);
      if (code != 0 || !fs::exists(output, ec)) {
        fs::remove(output, ec);
        const std::string why = tail(log);
        throw MediaError("o ffmpeg não conseguiu converter " + utf8(next.input.filename()) + (why.empty() ? "" : ": " + why));
      }
      update(ImportState::Done, "media/" + name + ".mov", "convertido para HAP Alpha");
    } catch (const std::exception& e) {
      update(ImportState::Failed, "", e.what());
    }
  }
}

}  // namespace smartcg
