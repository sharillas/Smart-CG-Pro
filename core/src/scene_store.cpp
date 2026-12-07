#include <smartcg/core/scene_store.h>

#include <nlohmann/json.hpp>
#include <smartcg/core/scene_json.h>

#include "store_util.h"

namespace smartcg {

namespace fs = std::filesystem;
using ordered_json = nlohmann::ordered_json;
using namespace store;

namespace {

// Confirma que o motor lê a cena; lança 422 com o motivo.
void validate(const std::string& text) {
  try {
    (void)parseScene(text);
  } catch (const SceneError& e) {
    fail(422, std::string("a cena tem erros: ") + e.what());
  }
}

// O JSON da cena como objeto, para lhe mexer sem perder o que o motor não usa. Lança 422.
ordered_json objectOf(std::string_view text) {
  ordered_json root = ordered_json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded() || !root.is_object()) fail(422, "a cena tem erros: não é um objeto JSON");
  return root;
}

std::string dump(const ordered_json& root) { return root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n"; }

}  // namespace

SceneStore::SceneStore(fs::path workspace, Writer writer)
    : root_(workspace / "cenas"), trash_(workspace / "lixo"), writer_(writer ? std::move(writer) : Writer(writeAtomically)) {}

fs::path SceneStore::dirOf(const std::string& id) const {
  // Um id de cena é o nome de uma pasta: sem separadores, sem "..", sem ":".
  if (!isValidSceneId(id) || id.find_first_of("/\\:") != std::string::npos) fail(400, "essa cena não tem um nome de pasta que sirva");
  const fs::path dir = root_ / fromUtf8(id);
  std::error_code ec;
  if (!fs::is_regular_file(dir / "scene.json", ec)) fail(404, "essa cena já não existe");
  return dir;
}

void SceneStore::write(const std::string& id, const std::string& text) const {
  if (!writer_(root_ / fromUtf8(id) / "scene.json", text)) fail(500, "não consegui gravar a cena no disco");
}

std::string SceneStore::create(const std::string& name, int width, int height) {
  const std::string clean = cleanName(name);
  if (width < kMinSceneSide || width > kMaxSceneSide || height < kMinSceneSide || height > kMaxSceneSide)
    fail(400, "a resolução tem de estar entre 16 e 16384 píxeis de lado");
  std::error_code ec;
  fs::create_directories(root_, ec);
  const std::string id = freeId(slugFor(clean), [&](const std::string& candidate) {
    std::error_code probe;
    return fs::exists(root_ / candidate, probe);
  });
  fs::create_directories(root_ / id, ec);
  if (ec) fail(500, "não consegui criar a pasta da cena");
  const ordered_json root = {{"format", "smartcg.scene"}, {"version", 1},     {"id", id},
                             {"name", clean},             {"width", width},   {"height", height},
                             {"defaultLayer", 10},        {"fields", ordered_json::array()},
                             {"nodes", ordered_json::array()},
                             {"segments", {{"in", {{"duration", 0.4}, {"tracks", ordered_json::array()}}}, {"out", {{"duration", 0.4}, {"tracks", ordered_json::array()}}}}}};
  try {
    write(id, dump(root));
  } catch (const RundownError&) {
    fs::remove_all(root_ / id, ec);  // uma cena a meio não fica
    throw;
  }
  return id;
}

void SceneStore::save(const std::string& id, std::string_view sceneJson) {
  dirOf(id);
  ordered_json root = objectOf(sceneJson);
  root["id"] = id;
  const std::string text = dump(root);
  validate(text);
  write(id, text);
}

std::string SceneStore::read(const std::string& id) const {
  std::string text;
  if (!readFile(dirOf(id) / "scene.json", text)) fail(404, "essa cena já não existe");
  return text;
}

void SceneStore::rename(const std::string& id, const std::string& name) {
  ordered_json root = objectOf(read(id));
  root["name"] = cleanName(name);
  write(id, dump(root));
}

std::string SceneStore::duplicate(const std::string& id) {
  const fs::path source = dirOf(id);
  ordered_json root = objectOf(read(id));
  const std::string oldName = root.value("name", id);
  const std::string name = oldName.substr(0, kMaxNameBytes - 10) + " (cópia)";
  const std::string copy = freeId(slugFor(name), [&](const std::string& candidate) {
    std::error_code probe;
    return fs::exists(root_ / candidate, probe);
  });
  std::error_code ec;
  fs::copy(source, root_ / copy, fs::copy_options::recursive, ec);
  if (ec) {
    fs::remove_all(root_ / copy, ec);
    fail(500, "não consegui copiar a pasta da cena");
  }
  root["id"] = copy;
  root["name"] = name;
  try {
    write(copy, dump(root));
  } catch (const RundownError&) {
    fs::remove_all(root_ / copy, ec);
    throw;
  }
  return copy;
}

std::string SceneStore::createFromPreset(const fs::path& presetDir, const std::string& name) {
  std::string text;
  if (!readFile(presetDir / "scene.json", text)) fail(404, "esse preset já não existe");
  ordered_json root = objectOf(text);
  const std::string chosen = name.empty() ? root.value("name", std::string()) : name;
  const std::string clean = cleanName(chosen);  // 400 se vazio ou comprido demais
  const std::string id = freeId(slugFor(clean), [&](const std::string& candidate) {
    std::error_code probe;
    return fs::exists(root_ / candidate, probe);
  });
  root["id"] = id;
  root["name"] = clean;
  const std::string scene = dump(root);
  validate(scene);  // antes de copiar nada
  std::error_code ec;
  fs::create_directories(root_, ec);
  fs::copy(presetDir, root_ / id, fs::copy_options::recursive, ec);
  if (!ec) fs::remove(root_ / id / "preset.json", ec);
  ec.clear();
  try {
    if (!fs::is_directory(root_ / id, ec)) fail(500, "não consegui copiar a pasta do preset");
    write(id, scene);
  } catch (const RundownError&) {
    fs::remove_all(root_ / id, ec);  // uma cena a meio não fica
    throw;
  }
  return id;
}

void SceneStore::remove(const std::string& id) { moveToTrash(trash_, dirOf(id), "cena-" + id); }

}  // namespace smartcg
