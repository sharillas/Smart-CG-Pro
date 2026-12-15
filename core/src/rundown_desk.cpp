#include <smartcg/core/rundown_desk.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace smartcg {

using Json = nlohmann::json;

namespace {

[[noreturn]] void fail(int status, const std::string& message) { throw RundownError(status, message); }

Json parseBody(std::string_view body) {
  Json parsed = Json::parse(body, nullptr, /*allow_exceptions=*/false);
  if (parsed.is_discarded() || !parsed.is_object()) fail(400, "o pedido não é um objeto JSON");
  return parsed;
}

// Um texto que tem de vir no pedido.
std::string text(const Json& body, const char* key) {
  const auto it = body.find(key);
  if (it == body.end() || !it->is_string()) fail(400, std::string("falta \"") + key + "\" no pedido");
  return it->get<std::string>();
}

// Um texto que pode não vir; se vier com outro tipo, o pedido é recusado.
std::optional<std::string> maybeText(const Json& body, const char* key) {
  const auto it = body.find(key);
  if (it == body.end()) return std::nullopt;
  if (!it->is_string()) fail(400, std::string("\"") + key + "\" tem de ser texto");
  return it->get<std::string>();
}

std::optional<int> maybeInt(const Json& body, const char* key) {
  const auto it = body.find(key);
  if (it == body.end()) return std::nullopt;
  if (!it->is_number_integer()) fail(400, std::string("\"") + key + "\" tem de ser um número inteiro");
  const long long value = it->get<long long>();
  if (value < -1000000 || value > 1000000) fail(400, std::string("\"") + key + "\" está fora dos limites");
  return static_cast<int>(value);
}

std::optional<double> maybeNumber(const Json& body, const char* key) {
  const auto it = body.find(key);
  if (it == body.end()) return std::nullopt;
  if (!it->is_number()) fail(400, std::string("\"") + key + "\" tem de ser um número");
  return it->get<double>();
}

std::optional<FieldValues> maybeFields(const Json& body) {
  const auto it = body.find("fields");
  if (it == body.end()) return std::nullopt;
  if (!it->is_object()) fail(400, "\"fields\" tem de ser um objeto com os textos dos campos");
  FieldValues fields;
  for (const auto& [id, value] : it->items()) {
    if (!value.is_string()) fail(400, "os campos têm de ser texto");
    fields[id] = value.get<std::string>();
  }
  return fields;
}

ItemEdit editFrom(const Json& body) {
  return {.name = maybeText(body, "name"), .layer = maybeInt(body, "layer"), .fields = maybeFields(body), .key = maybeText(body, "key"),
          .duration = maybeNumber(body, "duration")};
}

std::string dump(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }

void check(const PlayoutPort::Result& result) {
  if (result.status != 200) fail(result.status, result.error.empty() ? "o motor recusou o pedido" : result.error);
}

}  // namespace

RundownDesk::RundownDesk(ProjectStore& store, PlayoutPort& port, int maxLayers) : store_(store), port_(port), maxLayers_(maxLayers) {}

void RundownDesk::openRundown(const std::string& project, const std::string& rundown, Rundown content) {
  project_ = project;
  rundownId_ = rundown;
  rundown_ = std::move(content);
  projectName_ = project;
  for (const ProjectInfo& info : store_.list())
    if (info.id == project) projectName_ = info.name;
  cursor_ = rundown_.items.empty() ? std::string() : rundown_.items.front().id;
  lastTaken_.clear();
  onAir_.clear();
  removed_.reset();
}

void RundownDesk::start(std::string_view sessionText, std::span<const JournalEntry> restored, double now) {
  const Json session = Json::parse(sessionText, nullptr, /*allow_exceptions=*/false);
  const auto sessionString = [&](const char* key) -> std::optional<std::string> {
    if (!session.is_object()) return std::nullopt;
    const auto it = session.find(key);
    if (it == session.end() || !it->is_string()) return std::nullopt;
    return it->get<std::string>();
  };

  // O que a sessão diz; depois o primeiro alinhamento que se consiga ler; por fim um projeto novo.
  bool opened = false, fromSession = false;
  const std::string wantedProject = sessionString("project").value_or(""), wantedRundown = sessionString("rundown").value_or("");
  if (store_.exists(wantedProject, wantedRundown)) {
    try {
      openRundown(wantedProject, wantedRundown, store_.load(wantedProject, wantedRundown));
      opened = fromSession = true;
    } catch (const RundownError&) {
    }
  }
  if (!opened) {
    for (const ProjectInfo& project : store_.list()) {
      for (const RundownInfo& rundown : project.rundowns) {
        if (opened || !rundown.error.empty()) continue;
        try {
          openRundown(project.id, rundown.id, store_.load(project.id, rundown.id));
          opened = true;
        } catch (const RundownError&) {
        }
      }
    }
  }
  if (!opened) {
    const std::string project = store_.createProject("Evento");
    openRundown(project, "alinhamento", store_.load(project, "alinhamento"));
  }

  if (fromSession) {
    if (const auto cursor = sessionString("cursor"); cursor && (cursor->empty() || findItem(rundown_, *cursor))) cursor_ = *cursor;
    if (const auto last = sessionString("lastTaken"); last && findItem(rundown_, *last)) lastTaken_ = *last;
    // As camadas que o motor repôs voltam a ficar ligadas ao item que lá estava, se a cena for a mesma.
    const auto onAir = session.find("onAir");
    if (onAir != session.end() && onAir->is_array()) {
      for (const Json& entry : *onAir) {
        if (!entry.is_object() || !entry.value("layer", Json()).is_number_integer() || !entry.value("item", Json()).is_string()) continue;
        const int layer = static_cast<int>(entry["layer"].get<long long>());
        const RundownItem* item = findItem(rundown_, entry["item"].get<std::string>());
        if (!item) continue;
        for (const JournalEntry& back : restored) {
          if (back.layer != layer || back.scene != item->scene) continue;
          // Os modelos do item: os dados que mudem a seguir continuam a chegar ao ar. (Um texto editado e ainda não
          // atualizado antes da falha também vai com o primeiro update dos dados.)
          onAir_[layer] = {.item = item->id, .scene = item->scene, .fields = back.fields, .templates = item->fields, .takenAt = now,
                           .endsAt = item->duration > 0 ? now + item->duration : 0};
        }
      }
    }
  }
  refreshPreview();
  revision_++;
}

bool RundownDesk::onAir(const std::string& item, bool* leaving) const {
  bool found = false, allLeaving = true;
  for (const auto& [layer, entry] : onAir_) {
    if (entry.item != item) continue;
    found = true;
    allLeaving = allLeaving && entry.leaving;
  }
  if (leaving) *leaving = found && allLeaving;
  return found;
}

std::string RundownDesk::idAfter(const std::string& item) const {
  const int index = indexOf(rundown_, item);
  if (index < 0 || index + 1 >= static_cast<int>(rundown_.items.size())) return {};
  return rundown_.items[static_cast<std::size_t>(index) + 1].id;
}

FieldValues RundownDesk::expanded(const FieldValues& fields) const {
  if (!data_) return fields;
  FieldValues out = fields;
  for (auto& [id, value] : out)
    if (DataStore::hasTemplate(value)) value = data_->expand(value);
  return out;
}

void RundownDesk::take(const RundownItem& item, bool advance, double now) {
  const FieldValues sent = expanded(item.fields);
  check(port_.play(item.scene, item.layer, sent));
  onAir_[item.layer] = {.item = item.id, .scene = item.scene, .fields = sent, .templates = item.fields, .takenAt = now,
                        .endsAt = item.duration > 0 ? now + item.duration : 0};
  lastTaken_ = item.id;
  if (advance) cursor_ = idAfter(item.id);
}

void RundownDesk::out(const std::string& item) {
  for (auto& [layer, entry] : onAir_) {
    if (entry.item != item) continue;
    check(port_.stop(layer));
    entry.leaving = true;
    entry.endsAt = 0;
  }
}

void RundownDesk::refreshPreview() {
  const RundownItem* item = findItem(rundown_, cursor_);
  const std::string scene = item ? item->scene : std::string();
  const FieldValues fields = item ? expanded(item->fields) : FieldValues{};
  if (previewSent_ && scene == previewScene_ && fields == previewFields_) return;
  const PlayoutPort::Result result = port_.preview(scene, fields);
  previewSent_ = true;
  previewScene_ = scene;
  previewFields_ = fields;
  previewError_ = result.status == 200 ? std::string() : (result.error.empty() ? "não consegui fazer a antevisão" : result.error);
  // O que não se consegue mostrar não pode deixar à vista o item anterior: quem opera tomava-o pelo escolhido.
  if (result.status != 200 && !scene.empty()) port_.preview(std::string(), FieldValues{});
}

std::string RundownDesk::command(std::string_view bodyText, double now) {
  const Json body = parseBody(bodyText);
  const std::string name = text(body, "command");
  Json reply = {{"ok", true}};

  // Altera uma cópia, grava-a e só então fica com ela: se o disco recusar, nada mudou.
  const auto mutate = [&](const auto& change) {
    Rundown copy = rundown_;
    change(copy);
    store_.save(project_, rundownId_, copy);
    rundown_ = std::move(copy);
  };
  const auto existing = [&](const std::string& id) -> const RundownItem& {
    const RundownItem* item = findItem(rundown_, id);
    if (!item) fail(404, "esse item já não está no alinhamento");
    return *item;
  };

  if (name == "add") {
    const std::string scene = text(body, "scene");
    const SceneFacts facts = port_.sceneFacts(scene);
    if (!facts.exists) fail(404, "essa cena não existe na pasta de trabalho");
    RundownItem item{.scene = scene, .layer = std::clamp(facts.defaultLayer, 1, maxLayers_)};
    for (const auto& [field, value] : facts.fields) item.fields[field] = value;
    const ItemEdit edit = editFrom(body);
    if (edit.name) item.name = *edit.name;
    if (edit.layer) item.layer = *edit.layer;
    if (edit.key) item.key = *edit.key;
    if (edit.duration) item.duration = *edit.duration;
    if (edit.fields)
      for (const auto& [field, value] : *edit.fields) item.fields[field] = value;
    const std::string after = maybeText(body, "after").value_or("");
    std::string id;
    mutate([&](Rundown& r) { id = addItem(r, item, after, maxLayers_); });
    cursor_ = id;
    reply["item"] = id;
  } else if (name == "edit") {
    const std::string id = text(body, "item");
    const ItemEdit edit = editFrom(body);
    mutate([&](Rundown& r) { editItem(r, id, edit, maxLayers_); });
  } else if (name == "remove") {
    const std::string id = text(body, "item");
    const int index = indexOf(rundown_, id);
    RundownItem removed;
    mutate([&](Rundown& r) { removed = removeItem(r, id); });
    removed_ = Removed{std::move(removed), index};
    if (cursor_ == id) {
      // O seguinte fica no lugar do removido; se era o último, o anterior.
      const auto size = static_cast<int>(rundown_.items.size());
      cursor_ = size == 0 ? std::string() : rundown_.items[static_cast<std::size_t>(std::min(index, size - 1))].id;
    }
  } else if (name == "restore-removed") {
    if (!removed_) fail(409, "não há nenhum item removido para repor");
    mutate([&](Rundown& r) { insertItem(r, removed_->item, removed_->index); });
    reply["item"] = removed_->item.id;
    removed_.reset();
  } else if (name == "move") {
    const std::string id = text(body, "item");
    const std::optional<int> to = maybeInt(body, "to");
    if (!to) fail(400, "falta \"to\" no pedido");
    mutate([&](Rundown& r) { moveItem(r, id, *to); });
  } else if (name == "duplicate") {
    const std::string id = text(body, "item");
    std::string copy;
    mutate([&](Rundown& r) { copy = duplicateItem(r, id); });
    cursor_ = copy;
    reply["item"] = copy;
  } else if (name == "cursor") {
    const std::string id = text(body, "item");
    if (!id.empty()) existing(id);
    cursor_ = id;
  } else if (name == "next") {
    if (!cursor_.empty()) cursor_ = idAfter(cursor_);
  } else if (name == "previous") {
    const int index = indexOf(rundown_, cursor_);
    if (cursor_.empty() || index < 0) cursor_ = rundown_.items.empty() ? std::string() : rundown_.items.back().id;
    else if (index > 0) cursor_ = rundown_.items[static_cast<std::size_t>(index) - 1].id;
  } else if (name == "take") {
    const std::optional<std::string> id = maybeText(body, "item");
    if (id && !id->empty()) {
      take(existing(*id), /*advance=*/false, now);
    } else {
      const RundownItem* item = findItem(rundown_, cursor_);
      if (!item) fail(409, "não há nenhum item na antevisão");
      const RundownItem copy = *item;  // take muda o cursor; o item fica onde está
      take(copy, /*advance=*/true, now);
    }
  } else if (name == "out") {
    const std::optional<std::string> id = maybeText(body, "item");
    if (id && !id->empty()) {
      existing(*id);
      if (!onAir(*id)) fail(409, "esse item não está no ar");
      out(*id);
    } else {
      if (lastTaken_.empty() || !onAir(lastTaken_)) fail(409, "o último item que entrou já não está no ar");
      out(lastTaken_);
    }
  } else if (name == "toggle") {
    const RundownItem item = existing(text(body, "item"));
    bool leaving = false;
    if (onAir(item.id, &leaving) && !leaving) out(item.id);
    else take(item, /*advance=*/false, now);
  } else if (name == "key") {
    const std::string key = text(body, "key");
    if (key.empty() || !validKey(key)) fail(400, "a tecla tem de ser de F1 a F12");
    const auto holder = std::find_if(rundown_.items.begin(), rundown_.items.end(), [&](const RundownItem& i) { return i.key == key; });
    if (holder == rundown_.items.end()) fail(404, "nenhum item tem a tecla " + key);
    const RundownItem item = *holder;
    bool leaving = false;
    if (onAir(item.id, &leaving) && !leaving) out(item.id);
    else take(item, /*advance=*/false, now);
  } else if (name == "clear") {
    check(port_.clearAll());
    clearedOutside();
  } else if (name == "update") {
    const RundownItem item = existing(text(body, "item"));
    if (!onAir(item.id)) fail(409, "esse item não está no ar");
    const FieldValues sent = expanded(item.fields);
    for (auto& [layer, entry] : onAir_) {
      if (entry.item != item.id) continue;
      check(port_.update(layer, sent));
      entry.fields = sent;
      entry.templates = item.fields;
    }
  } else {
    fail(400, "não conheço o comando \"" + name + "\"");
  }

  refreshPreview();
  revision_++;
  return dump(reply);
}

void RundownDesk::changeRundown(const std::string& project, const std::string& rundown, const std::function<void(Rundown&)>& change) {
  if (!isOpen(project, rundown)) {
    Rundown copy = store_.load(project, rundown);
    change(copy);
    store_.save(project, rundown, copy);
    revision_++;
    return;
  }
  Rundown copy = rundown_;
  change(copy);
  store_.save(project_, rundownId_, copy);
  rundown_ = std::move(copy);
  // O item da antevisão pode ter saído: fica o primeiro. Um alinhamento que estava vazio (ou acabado) e ganha itens
  // volta a ter antevisão se nada foi ao ar a partir dele.
  if (!cursor_.empty() && !findItem(rundown_, cursor_)) cursor_ = rundown_.items.empty() ? std::string() : rundown_.items.front().id;
  else if (cursor_.empty() && lastTaken_.empty() && !rundown_.items.empty()) cursor_ = rundown_.items.front().id;
  refreshPreview();
  revision_++;
}

std::string RundownDesk::projectsCommand(std::string_view bodyText, double now) {
  (void)now;
  const Json body = parseBody(bodyText);
  const std::string name = text(body, "command");
  Json reply = {{"ok", true}};

  if (name == "create") {
    const std::string id = store_.createProject(text(body, "name"));
    reply["project"] = id;
    reply["rundown"] = "alinhamento";
  } else if (name == "rename") {
    const std::string project = text(body, "project");
    store_.renameProject(project, text(body, "name"));
    if (project == project_)
      for (const ProjectInfo& info : store_.list())
        if (info.id == project) projectName_ = info.name;
  } else if (name == "delete") {
    const std::string project = text(body, "project");
    if (project == project_) fail(409, "o projeto que está aberto não se pode apagar");
    store_.deleteProject(project);
  } else if (name == "create-rundown") {
    const std::string project = text(body, "project");
    reply["project"] = project;
    reply["rundown"] = store_.createRundown(project, text(body, "name"));
  } else if (name == "rename-rundown") {
    const std::string project = text(body, "project"), rundown = text(body, "rundown"), newName = text(body, "name");
    store_.renameRundown(project, rundown, newName);
    if (project == project_ && rundown == rundownId_) rundown_.name = store_.load(project, rundown).name;
  } else if (name == "duplicate-rundown") {
    const std::string project = text(body, "project");
    reply["project"] = project;
    reply["rundown"] = store_.duplicateRundown(project, text(body, "rundown"));
  } else if (name == "delete-rundown") {
    const std::string project = text(body, "project"), rundown = text(body, "rundown");
    if (project == project_ && rundown == rundownId_) fail(409, "o alinhamento que está aberto não se pode apagar");
    store_.deleteRundown(project, rundown);
  } else if (name == "open") {
    const std::string project = text(body, "project"), rundown = text(body, "rundown");
    Rundown content = store_.load(project, rundown);  // lança antes de se mexer no que está aberto
    openRundown(project, rundown, std::move(content));
    refreshPreview();
  } else {
    fail(400, "não conheço o comando \"" + name + "\"");
  }
  revision_++;
  return dump(reply);
}

void RundownDesk::tick(std::span<const LayerInfo> layers, double now) {
  bool changed = false;
  for (auto it = onAir_.begin(); it != onAir_.end();) {
    OnAir& entry = it->second;
    if (now - entry.takenAt < kTakeGrace) {  // o estado pode ainda ser o de antes de o item entrar
      ++it;
      continue;
    }
    const auto seen = std::find_if(layers.begin(), layers.end(), [&](const LayerInfo& info) { return info.layer == it->first; });
    if (seen == layers.end() || seen->scene != entry.scene) {
      it = onAir_.erase(it);
      changed = true;
      continue;
    }
    const bool leaving = seen->state == "out";
    if (leaving != entry.leaving) {
      entry.leaving = leaving;
      changed = true;
    }
    ++it;
  }
  // Os que chegaram ao fim do seu tempo saem, uma só vez.
  for (auto& [layer, entry] : onAir_) {
    if (entry.endsAt <= 0 || now < entry.endsAt || entry.leaving) continue;
    entry.endsAt = 0;
    if (port_.stop(layer).status == 200) entry.leaving = true;
    changed = true;
  }
  if (changed) revision_++;
}

void RundownDesk::dataChanged(double) {
  bool changed = false;
  for (auto& [layer, entry] : onAir_) {
    if (entry.leaving) continue;
    const FieldValues wanted = expanded(entry.templates);
    if (wanted == entry.fields) continue;
    if (port_.update(layer, wanted).status != 200) continue;  // fica como estava: tenta-se de novo na vez seguinte
    entry.fields = wanted;
    changed = true;
  }
  refreshPreview();
  if (changed) revision_++;
}

void RundownDesk::playedOutside(int layer) {
  if (onAir_.erase(layer) > 0) revision_++;
}

void RundownDesk::sceneChanged(const std::string& scene) {
  if (previewSent_ && previewScene_ == scene) {
    previewSent_ = false;
    refreshPreview();
  }
  revision_++;
}

void RundownDesk::clearedOutside() {
  if (onAir_.empty()) return;
  onAir_.clear();
  revision_++;
}

std::string RundownDesk::json(double now) const {
  std::map<std::string, SceneFacts> facts;
  const auto factsOf = [&](const std::string& scene) -> const SceneFacts& {
    auto it = facts.find(scene);
    if (it == facts.end()) it = facts.emplace(scene, port_.sceneFacts(scene)).first;
    return it->second;
  };

  nlohmann::json items = nlohmann::json::array();
  for (const RundownItem& item : rundown_.items) {
    const SceneFacts& scene = factsOf(item.scene);
    std::vector<std::string> order;
    for (const auto& [field, value] : scene.fields) order.push_back(field);
    bool leaving = false, dirty = false;
    const bool air = onAir(item.id, &leaving);
    if (air) {
      const FieldValues wanted = expanded(item.fields);
      for (const auto& [layer, entry] : onAir_)
        if (entry.item == item.id && !entry.leaving && entry.fields != wanted) dirty = true;
    }
    items.push_back({{"id", item.id},
                     {"scene", item.scene},
                     {"sceneName", scene.exists && !scene.name.empty() ? scene.name : item.scene},
                     {"title", itemTitle(item, order)},
                     {"name", item.name},
                     {"layer", item.layer},
                     {"fields", item.fields},
                     {"key", item.key},
                     {"duration", item.duration},
                     {"status", !air ? "" : leaving ? "leaving" : "onair"},
                     {"dirty", dirty},
                     {"problem", !scene.exists ? std::string("cena em falta") : scene.error}});
  }

  nlohmann::json air = nlohmann::json::array();
  for (const auto& [layer, entry] : onAir_) {
    nlohmann::json j = {{"layer", layer}, {"item", entry.item}, {"state", entry.leaving ? "leaving" : "onair"}, {"remainingMs", nullptr}};
    if (entry.endsAt > 0) j["remainingMs"] = static_cast<long long>(std::llround(std::max(0.0, entry.endsAt - now) * 1000.0));
    air.push_back(std::move(j));
  }

  const nlohmann::json root = {{"revision", revision_},
                               {"project", {{"id", project_}, {"name", projectName_}}},
                               {"rundown", {{"id", rundownId_}, {"name", rundown_.name}}},
                               {"items", std::move(items)},
                               {"cursor", cursor_},
                               {"lastTaken", lastTaken_},
                               {"canUndo", removed_.has_value()},
                               {"onAir", std::move(air)},
                               {"previewError", previewError_}};
  return dump(root);
}

std::string RundownDesk::projectsJson() const {
  nlohmann::json projects = nlohmann::json::array();
  for (const ProjectInfo& project : store_.list()) {
    nlohmann::json rundowns = nlohmann::json::array();
    for (const RundownInfo& rundown : project.rundowns)
      rundowns.push_back({{"id", rundown.id}, {"name", rundown.name}, {"items", rundown.items}, {"error", rundown.error}});
    projects.push_back({{"id", project.id}, {"name", project.name}, {"rundowns", std::move(rundowns)}});
  }
  const nlohmann::json root = {{"projects", std::move(projects)}, {"open", {{"project", project_}, {"rundown", rundownId_}}}};
  return dump(root);
}

std::string RundownDesk::sessionJson() const {
  nlohmann::json air = nlohmann::json::array();
  for (const auto& [layer, entry] : onAir_) air.push_back({{"layer", layer}, {"item", entry.item}});
  const nlohmann::json root = {{"version", 1}, {"project", project_}, {"rundown", rundownId_}, {"cursor", cursor_}, {"lastTaken", lastTaken_}, {"onAir", std::move(air)}};
  return root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
}

}  // namespace smartcg
