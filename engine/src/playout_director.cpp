#include "playout_director.h"

#include <smartcg/core/scene_json.h>

#include <exception>
#include <utility>

#include "svg_decoder.h"

namespace smartcg {
namespace {

constexpr const char* kBusy = "pedidos demais ao mesmo tempo; repita";

}  // namespace

PlayoutDirector::PlayoutDirector(GpuDevice& gpu, SceneLibrary& library, FrameLoop& loop)
    : library_(library), loop_(loop), preparer_(gpu), shadow_(20) {
  preparer_.setVectorDecoder(decodeSvg);
}

// Os SVG desenham-se no tamanho a que vão sair; a resolução da saída pode ter mudado desde o último pedido.
void PlayoutDirector::followOutputSize() {
  const EngineStatus status = loop_.status();
  preparer_.setOutputSize(status.width, status.height);
}

PlayoutResult PlayoutDirector::put(Command::Type type, const std::string& sceneId, int layer, const FieldValues& fields) {
  std::shared_ptr<const Scene> scene;
  try {
    scene = library_.load(sceneId);
  } catch (const SceneError& e) {
    return {422, "a cena \"" + sceneId + "\" tem erros: " + e.what(), layer};
  }
  if (!scene) return {404, "a cena \"" + sceneId + "\" não existe", layer};
  if (layer == 0) layer = scene->defaultLayer;

  // Prepara tudo antes de mexer no que está no ar. As imagens abrem-se sempre de novo: o ficheiro pode ter mudado.
  std::shared_ptr<const PreparedLayer> prepared;
  try {
    followOutputSize();
    prepared = preparer_.prepare(scene, fields, library_.dirOf(sceneId), nullptr);
  } catch (const std::exception& e) {
    return {422, "a cena \"" + sceneId + "\" não pode ir para o ar: " + e.what(), layer};
  }

  if (!loop_.submit({type, layer, scene, fields, prepared})) return {503, kBusy, layer};
  shadow_.set(layer, {std::move(scene), fields, std::move(prepared)});
  return {200, {}, layer};
}

PlayoutResult PlayoutDirector::play(const std::string& sceneId, int layer, const FieldValues& fields) {
  return put(Command::Type::Take, sceneId, layer, fields);
}

PlayoutResult PlayoutDirector::restore(int layer, const std::string& sceneId, const FieldValues& fields) {
  return put(Command::Type::Restore, sceneId, layer, fields);
}

PlayoutResult PlayoutDirector::update(int layer, const FieldValues& fields) {
  const PlayoutShadow::Entry* current = shadow_.at(layer);
  if (!current || fields.empty()) return {200, {}, layer};  // nada nessa camada, ou nada para mudar

  const std::shared_ptr<const Scene> scene = current->scene;
  FieldValues merged = shadow_.merged(layer, fields);
  std::shared_ptr<const PreparedLayer> prepared;
  try {
    followOutputSize();
    prepared = preparer_.prepare(scene, merged, library_.dirOf(scene->id), dynamic_cast<const PreparedLayer*>(current->resources.get()));
  } catch (const std::exception& e) {
    return {422, "a camada " + std::to_string(layer) + " não pôde ser atualizada: " + e.what(), layer};
  }

  if (!loop_.submit({Command::Type::Update, layer, nullptr, fields, prepared})) return {503, kBusy, layer};
  shadow_.set(layer, {scene, std::move(merged), std::move(prepared)});
  return {200, {}, layer};
}

PlayoutResult PlayoutDirector::preview(const std::string& sceneId, const FieldValues& fields) {
  if (sceneId.empty()) {
    if (!loop_.submit({Command::Type::Preview})) return {503, kBusy, 0};
    preview_.reset();
    return {200, {}, 0};
  }
  std::shared_ptr<const Scene> scene;
  try {
    scene = library_.load(sceneId);
  } catch (const SceneError& e) {
    return {422, "a cena \"" + sceneId + "\" tem erros: " + e.what(), 0};
  }
  if (!scene) return {404, "a cena \"" + sceneId + "\" não existe", 0};
  std::shared_ptr<const PreparedLayer> prepared;
  try {
    // As texturas da antevisão anterior servem se for a mesma cena (é o caso de quem está a escrever num campo).
    followOutputSize();
    prepared = preparer_.prepare(scene, fields, library_.dirOf(sceneId), preview_ && preview_->scene == scene ? preview_.get() : nullptr);
  } catch (const std::exception& e) {
    return {422, "a cena \"" + sceneId + "\" não pode ser mostrada: " + e.what(), 0};
  }
  if (!loop_.submit({Command::Type::Preview, 0, scene, fields, prepared})) return {503, kBusy, 0};
  preview_ = std::move(prepared);
  return {200, {}, 0};
}

EditorResult PlayoutDirector::editor(const std::string& sceneId, std::string_view sceneJson, const FieldValues& fields, int segment, double t) {
  if (sceneJson.empty()) {
    if (!loop_.submit({Command::Type::Editor})) return {503, kBusy};
    editorJson_.clear();
    editorScene_.reset();
    editor_.reset();
    return {};
  }
  if (!isValidSceneId(sceneId) || sceneId.find_first_of("/\\:") != std::string::npos) return {400, "essa cena não tem um nome de pasta que sirva"};

  std::shared_ptr<const Scene> scene = editorScene_;
  std::shared_ptr<const PreparedLayer> prepared = editor_;
  const bool sameDraft = scene && prepared && sceneId == editorId_ && sceneJson == editorJson_;
  if (!sameDraft || fields != editorFields_) {
    if (!sameDraft) {
      try {
        scene = std::make_shared<const Scene>(parseScene(sceneJson));
      } catch (const SceneError& e) {
        return {422, e.what()};
      }
    }
    try {
      // O que não mudou desde o rascunho anterior aproveita-se: mover um nó não volta a abrir as imagens.
      followOutputSize();
      prepared = preparer_.prepare(scene, fields, library_.dirOf(sceneId), editor_.get());
    } catch (const std::exception& e) {
      return {422, e.what()};
    }
  }
  if (!loop_.submit({Command::Type::Editor, segment, scene, fields, prepared, t})) return {503, kBusy};
  editorId_ = sceneId;
  editorJson_.assign(sceneJson);
  editorFields_ = fields;
  editorScene_ = scene;
  editor_ = prepared;
  return {200, {}, scene->width, scene->height, nodeBoxes(*scene, *prepared)};
}

PlayoutResult PlayoutDirector::stop(int layer) {
  if (!loop_.submit({Command::Type::Out, layer})) return {503, kBusy, layer};
  return {200, {}, layer};
}

PlayoutResult PlayoutDirector::clearAll() {
  if (!loop_.submit({Command::Type::ClearAll})) return {503, kBusy, 0};
  shadow_.clearAll();
  return {200, {}, 0};
}

}  // namespace smartcg
