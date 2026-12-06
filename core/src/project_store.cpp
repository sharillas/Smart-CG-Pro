#include <smartcg/core/project_store.h>

#include <nlohmann/json.hpp>

#include "store_util.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace smartcg {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

using namespace store;

std::string projectJson(const std::string& name) {
  const json root = {{"format", "smartcg.project"}, {"version", 1}, {"name", name}};
  return root.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

// O nome gravado no projeto; o id se o ficheiro faltar ou não se perceber.
std::string projectName(const fs::path& dir, const std::string& id) {
  std::string text;
  if (!readFile(dir / "projeto.json", text)) return id;
  const json root = json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (!root.is_object()) return id;
  const auto name = root.find("name");
  if (name == root.end() || !name->is_string() || name->get_ref<const std::string&>().empty()) return id;
  return name->get<std::string>().substr(0, kMaxNameBytes);
}


}  // namespace

ProjectStore::ProjectStore(fs::path workspace, Writer writer)
    : root_(workspace / "projetos"), trash_(workspace / "lixo"), writer_(writer ? std::move(writer) : Writer(writeAtomically)) {}

fs::path ProjectStore::projectDir(const std::string& project) const {
  if (!validId(project)) fail(400, "esse projeto não tem um nome de pasta que sirva");
  const fs::path dir = root_ / project;
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) fail(404, "esse projeto já não existe");
  return dir;
}

fs::path ProjectStore::rundownFile(const std::string& project, const std::string& rundown) const {
  const fs::path dir = projectDir(project);
  if (!validId(rundown)) fail(400, "esse alinhamento não tem um nome de ficheiro que sirva");
  const fs::path file = dir / "alinhamentos" / (rundown + ".json");
  std::error_code ec;
  if (!fs::is_regular_file(file, ec)) fail(404, "esse alinhamento já não existe");
  return file;
}

void ProjectStore::write(const fs::path& file, const std::string& content) const {
  if (!writer_(file, content)) fail(500, "não consegui gravar no disco");
}

void ProjectStore::toTrash(const fs::path& what, const std::string& label) const { moveToTrash(trash_, what, label); }

std::vector<ProjectInfo> ProjectStore::list() const {
  std::vector<ProjectInfo> projects;
  std::error_code ec;
  for (fs::directory_iterator it(root_, ec), end; !ec && it != end; it.increment(ec)) {
    if (!it->is_directory(ec)) continue;
    ProjectInfo project;
    project.id = utf8(it->path().filename());
    if (!validId(project.id)) continue;
    project.name = projectName(it->path(), project.id);

    std::error_code inner;
    for (fs::directory_iterator file(it->path() / "alinhamentos", inner), last; !inner && file != last; file.increment(inner)) {
      if (!file->is_regular_file(inner) || file->path().extension() != ".json") continue;
      RundownInfo info;
      info.id = utf8(file->path().stem());
      if (!validId(info.id)) continue;
      info.name = info.id;
      std::string text;
      if (!readFile(file->path(), text)) {
        info.error = "não consigo ler o ficheiro";
      } else {
        try {
          const Rundown rundown = parseRundown(text);
          if (!rundown.name.empty()) info.name = rundown.name;
          info.items = static_cast<int>(rundown.items.size());
        } catch (const RundownError& e) {
          info.error = e.what();
        }
      }
      project.rundowns.push_back(std::move(info));
    }
    std::sort(project.rundowns.begin(), project.rundowns.end(),
              [](const RundownInfo& a, const RundownInfo& b) { return lessByName(a.name, b.name) || (!lessByName(b.name, a.name) && a.id < b.id); });
    projects.push_back(std::move(project));
  }
  std::sort(projects.begin(), projects.end(),
            [](const ProjectInfo& a, const ProjectInfo& b) { return lessByName(a.name, b.name) || (!lessByName(b.name, a.name) && a.id < b.id); });
  return projects;
}

std::string ProjectStore::createProject(const std::string& name) {
  const std::string clean = cleanName(name);
  std::error_code ec;
  fs::create_directories(root_, ec);
  const std::string id = freeId(slugFor(clean), [&](const std::string& candidate) { std::error_code probe; return fs::exists(root_ / candidate, probe); });
  const fs::path dir = root_ / id;
  fs::create_directories(dir / "alinhamentos", ec);
  if (ec) fail(500, "não consegui criar a pasta do projeto");
  try {
    write(dir / "projeto.json", projectJson(clean));
    write(dir / "alinhamentos" / "alinhamento.json", rundownJson(Rundown{.name = "Alinhamento"}));
  } catch (const RundownError&) {
    fs::remove_all(dir, ec);  // um projeto a meio não fica
    throw;
  }
  return id;
}

void ProjectStore::renameProject(const std::string& project, const std::string& name) {
  const fs::path dir = projectDir(project);
  write(dir / "projeto.json", projectJson(cleanName(name)));
}

void ProjectStore::deleteProject(const std::string& project) { toTrash(projectDir(project), project); }

std::string ProjectStore::createRundown(const std::string& project, const std::string& name) {
  const fs::path dir = projectDir(project) / "alinhamentos";
  const std::string clean = cleanName(name);
  std::error_code ec;
  fs::create_directories(dir, ec);
  const std::string id = freeId(slugFor(clean), [&](const std::string& candidate) { std::error_code probe; return fs::exists(dir / (candidate + ".json"), probe); });
  write(dir / (id + ".json"), rundownJson(Rundown{.name = clean}));
  return id;
}

void ProjectStore::renameRundown(const std::string& project, const std::string& rundown, const std::string& name) {
  Rundown content = load(project, rundown);
  content.name = cleanName(name);
  save(project, rundown, content);
}

std::string ProjectStore::duplicateRundown(const std::string& project, const std::string& rundown) {
  Rundown content = load(project, rundown);
  const fs::path dir = projectDir(project) / "alinhamentos";
  content.name = content.name.substr(0, kMaxNameBytes - 10) + " (cópia)";
  const std::string id = freeId(slugFor(content.name), [&](const std::string& candidate) { std::error_code probe; return fs::exists(dir / (candidate + ".json"), probe); });
  write(dir / (id + ".json"), rundownJson(content));
  return id;
}

void ProjectStore::deleteRundown(const std::string& project, const std::string& rundown) {
  toTrash(rundownFile(project, rundown), project + "-" + rundown + ".json");
}

bool ProjectStore::exists(const std::string& project, const std::string& rundown) const {
  if (!validId(project) || !validId(rundown)) return false;
  std::error_code ec;
  return fs::is_regular_file(root_ / project / "alinhamentos" / (rundown + ".json"), ec);
}

Rundown ProjectStore::load(const std::string& project, const std::string& rundown) const {
  std::string text;
  if (!readFile(rundownFile(project, rundown), text)) fail(422, "não consigo ler o ficheiro do alinhamento");
  Rundown content = parseRundown(text);
  if (content.name.empty()) content.name = rundown;
  return content;
}

void ProjectStore::save(const std::string& project, const std::string& rundown, const Rundown& content) {
  write(rundownFile(project, rundown), rundownJson(content));
}

}  // namespace smartcg
