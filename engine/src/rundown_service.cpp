#include "rundown_service.h"

#include <smartcg/core/scene_json.h>

#include <fstream>
#include <sstream>

#include "journal_writer.h"
#include "log.h"

namespace smartcg {

// A porta da mesa para o motor: o playout e as cenas que já existem.
class RundownService::Port : public PlayoutPort {
 public:
  Port(SceneLibrary& library, PlayoutDirector& director) : library_(library), director_(director) {}

  Result play(const std::string& scene, int layer, const FieldValues& fields) override { return from(director_.play(scene, layer, fields)); }
  Result update(int layer, const FieldValues& fields) override { return from(director_.update(layer, fields)); }
  Result stop(int layer) override { return from(director_.stop(layer)); }
  Result clearAll() override { return from(director_.clearAll()); }
  Result preview(const std::string& scene, const FieldValues& fields) override { return from(director_.preview(scene, fields)); }

  SceneFacts sceneFacts(const std::string& scene) override {
    SceneFacts facts;
    if (!isValidSceneId(scene)) return facts;
    try {
      const std::shared_ptr<const Scene> loaded = library_.load(scene);
      if (!loaded) return facts;
      facts.exists = true;
      facts.name = loaded->name;
      facts.defaultLayer = loaded->defaultLayer;
      for (const Field& field : loaded->fields) facts.fields.emplace_back(field.id, field.defaultValue);
    } catch (const SceneError& e) {
      // A pasta existe mas o ficheiro tem erros: o item fica no alinhamento, com o motivo.
      facts.exists = true;
      facts.name = scene;
      facts.error = std::string("a cena tem erros: ") + e.what();
    }
    return facts;
  }

 private:
  static Result from(const PlayoutResult& result) { return {result.status, result.error}; }
  SceneLibrary& library_;
  PlayoutDirector& director_;
};

RundownService::RundownService(FrameLoop& loop, SceneLibrary& library, PlayoutDirector& director, const std::filesystem::path& workspace)
    : loop_(loop),
      sessionFile_(workspace / "estado" / "sessao.json"),
      store_(workspace, [](const std::filesystem::path& file, const std::string& content) { return writeFileAtomically(file, content); }),
      port_(std::make_unique<Port>(library, director)),
      desk_(std::make_unique<RundownDesk>(store_, *port_, loop.status().maxLayers)) {
  clock_.start();
}

RundownService::~RundownService() = default;

double RundownService::now() const { return static_cast<double>(clock_.nsecsElapsed()) / 1e9; }

void RundownService::start(std::span<const JournalEntry> restored) {
  std::string session;
  if (std::ifstream in(sessionFile_, std::ios::binary); in) {
    std::ostringstream text;
    text << in.rdbuf();
    session = text.str();
  }
  try {
    desk_->start(session, restored, now());
  } catch (const std::exception& e) {
    // Sem disco para os projetos o motor continua a servir o playout direto; o alinhamento fica vazio.
    logLine(std::string("não consegui abrir nenhum alinhamento: ") + e.what());
  }
  saveSession();

  QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] {
    desk_->tick(loop_.status().layers, now());
    saveSession();
  });
  timer_.start(50);
}

void RundownService::saveSession() {
  if (desk_->revision() == savedRevision_) return;
  savedRevision_ = desk_->revision();
  const std::string session = desk_->sessionJson();
  if (session == savedSession_) return;
  if (writeFileAtomically(sessionFile_, session)) savedSession_ = session;
  else logLine("não consegui gravar a sessão do alinhamento");
}

void RundownService::closeSession() {
  timer_.stop();
  desk_->clearedOutside();
  saveSession();
}

}  // namespace smartcg
