#include <smartcg/core/mos_gateway.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace smartcg {
namespace {

using Json = nlohmann::json;

[[noreturn]] void fail(int status, const std::string& message) { throw RundownError(status, message); }

std::string clip(std::string text, std::size_t bytes) {
  if (text.size() <= bytes) return text;
  text.resize(bytes);
  while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();  // não corta um carácter ao meio
  if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back();
  return text;
}

std::string lower(std::string text) {
  for (char& c : text)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return text;
}

bool isRoMessage(MosKind kind) {
  switch (kind) {
    case MosKind::Heartbeat:
    case MosKind::ReqMachInfo:
    case MosKind::Other:
      return false;
    default:
      return true;
  }
}

}  // namespace

MosGateway::MosGateway(RundownDesk& desk, ProjectStore& store, MosConfig config, std::filesystem::path stateFile)
    : desk_(desk), store_(store), config_(std::move(config)), stateFile_(std::move(stateFile)) {
  loadState();
}

std::string MosGateway::ensureProject() {
  for (const ProjectInfo& info : store_.list())
    if (info.name == config_.project) return project_ = info.id;
  return project_ = store_.createProject(config_.project);
}

RundownItem MosGateway::build(const MosItem& item, std::string& scene) const {
  scene = lower(item.scene.empty() ? item.objID : item.scene);
  if (scene.empty()) fail(400, "o item \"" + item.itemID + "\" não diz que cena é (falta <scene> no payload e o objID está vazio)");
  if (!validId(scene)) fail(400, "\"" + scene + "\" não serve de nome de cena (letras minúsculas, algarismos e hífenes)");
  const SceneFacts facts = desk_.sceneFacts(scene);
  RundownItem built;
  built.scene = scene;
  built.layer = std::clamp(item.layer ? *item.layer : (facts.exists ? facts.defaultLayer : 10), 1, desk_.maxLayers());
  for (const auto& [field, value] : facts.fields) built.fields[field] = value;
  for (const auto& [field, value] : item.fields) built.fields[field] = clip(value, kMaxFieldBytes);
  built.name = clip(item.name.empty() ? item.slug : item.name, kMaxNameBytes);
  if (item.duration) built.duration = std::clamp(*item.duration, 0.0, kMaxDuration);
  if (validKey(item.key)) built.key = item.key;
  return built;
}

// Põe `incoming` no lugar dos `removeCount` itens que começam em `at`. Um item que já existia (mesmo id do MOS e mesma
// cena) muda no sítio e mantém o seu id e o que tem no ar; os outros entram e os que sobram saem do alinhamento.
void MosGateway::spliceItems(Rundown& rundown, StoryState& story, std::size_t at, std::size_t removeCount, const std::vector<MosItem>& incoming) {
  at = std::min(at, story.items.size());
  removeCount = std::min(removeCount, story.items.size() - at);
  const std::vector<ItemRef> old(story.items.begin() + static_cast<std::ptrdiff_t>(at), story.items.begin() + static_cast<std::ptrdiff_t>(at + removeCount));
  story.items.erase(story.items.begin() + static_cast<std::ptrdiff_t>(at), story.items.begin() + static_cast<std::ptrdiff_t>(at + removeCount));
  std::vector<bool> reused(old.size(), false);
  std::vector<ItemRef> fresh;
  for (const MosItem& incomingItem : incoming) {
    std::string scene;
    RundownItem built = build(incomingItem, scene);
    int match = -1;
    for (std::size_t i = 0; i < old.size(); i++)
      if (!reused[i] && !incomingItem.itemID.empty() && old[i].mosId == incomingItem.itemID && old[i].scene == scene && findItem(rundown, old[i].rundownId)) {
        match = static_cast<int>(i);
        break;
      }
    if (match >= 0) {
      reused[static_cast<std::size_t>(match)] = true;
      ItemEdit edit;
      edit.name = built.name;
      edit.layer = built.layer;
      edit.fields = built.fields;
      edit.duration = built.duration;
      edit.key = built.key;
      editItem(rundown, old[static_cast<std::size_t>(match)].rundownId, edit, desk_.maxLayers());
      fresh.push_back({incomingItem.itemID, old[static_cast<std::size_t>(match)].rundownId, scene});
    } else {
      const std::string id = addItem(rundown, std::move(built), "", desk_.maxLayers());
      fresh.push_back({incomingItem.itemID, id, scene});
    }
  }
  for (std::size_t i = 0; i < old.size(); i++)
    if (!reused[i] && findItem(rundown, old[i].rundownId)) removeItem(rundown, old[i].rundownId);
  story.items.insert(story.items.begin() + static_cast<std::ptrdiff_t>(at), fresh.begin(), fresh.end());
}

// Põe os itens do alinhamento pela ordem das histórias do MOS; o que não é do MOS fica para o fim.
void MosGateway::syncOrder(Rundown& rundown, RoState& state) {
  int index = 0;
  for (StoryState& story : state.stories)
    for (const ItemRef& ref : story.items)
      if (findItem(rundown, ref.rundownId)) moveItem(rundown, ref.rundownId, index++);
}

void MosGateway::apply(const MosMessage& message, Rundown& rundown, RoState& state) {
  // O operador pode ter apagado itens à mão: o mapa esquece-os.
  for (StoryState& story : state.stories)
    story.items.erase(std::remove_if(story.items.begin(), story.items.end(), [&](const ItemRef& ref) { return !findItem(rundown, ref.rundownId); }), story.items.end());

  const auto storyIndex = [&](const std::string& id) -> int {
    for (std::size_t i = 0; i < state.stories.size(); i++)
      if (state.stories[i].id == id) return static_cast<int>(i);
    return -1;
  };
  const auto needStory = [&](const std::string& id) -> std::size_t {
    const int at = storyIndex(id);
    if (at < 0) fail(404, "a história \"" + id + "\" não existe neste alinhamento");
    return static_cast<std::size_t>(at);
  };
  const auto dropStory = [&](std::size_t at) {
    for (const ItemRef& ref : state.stories[at].items)
      if (findItem(rundown, ref.rundownId)) removeItem(rundown, ref.rundownId);
    state.stories.erase(state.stories.begin() + static_cast<std::ptrdiff_t>(at));
  };
  const auto storyFrom = [&](const MosStory& incoming) {
    StoryState story{incoming.storyID, incoming.slug, {}};
    spliceItems(rundown, story, 0, 0, incoming.items);
    return story;
  };
  // Uma história nova que tem o id de uma que já está: muda no sítio dela, em vez de ficar duplicada.
  const auto fillStories = [&](const std::vector<MosStory>& incoming) {
    std::vector<StoryState> out;
    for (const MosStory& story : incoming) {
      const int existing = story.storyID.empty() ? -1 : storyIndex(story.storyID);
      if (existing >= 0) {
        StoryState taken = std::move(state.stories[static_cast<std::size_t>(existing)]);
        state.stories.erase(state.stories.begin() + existing);
        taken.slug = story.slug;
        spliceItems(rundown, taken, 0, taken.items.size(), story.items);
        out.push_back(std::move(taken));
      } else {
        out.push_back(storyFrom(story));
      }
    }
    return out;
  };

  switch (message.kind) {
    case MosKind::RoCreate:
    case MosKind::RoReplace: {
      std::vector<StoryState> next = fillStories(message.stories);
      while (!state.stories.empty()) dropStory(0);  // as histórias que o NCS já não manda
      state.stories = std::move(next);
      state.slug = message.roSlug;
      break;
    }
    case MosKind::RoStoryAppend: {
      std::vector<StoryState> add = fillStories(message.stories);
      for (StoryState& story : add) state.stories.push_back(std::move(story));
      break;
    }
    case MosKind::RoStoryInsert: {
      const std::size_t before = message.storyIDs.empty() ? state.stories.size() : needStory(message.storyIDs.front());
      const std::string beforeId = before < state.stories.size() ? state.stories[before].id : std::string();
      std::vector<StoryState> add = fillStories(message.stories);
      const int at = beforeId.empty() ? static_cast<int>(state.stories.size()) : storyIndex(beforeId);
      state.stories.insert(state.stories.begin() + at, std::make_move_iterator(add.begin()), std::make_move_iterator(add.end()));
      break;
    }
    case MosKind::RoStoryReplace: {
      if (message.storyIDs.empty()) fail(400, "falta o storyID da história a substituir");
      const std::string target = message.storyIDs.front();
      const std::size_t targetAt = needStory(target);
      // A posição guarda-se pela história que vem a seguir, que não se mexe quando as outras entram e saem.
      const std::string nextId = targetAt + 1 < state.stories.size() ? state.stories[targetAt + 1].id : std::string();
      std::vector<StoryState> add = fillStories(message.stories);  // as que têm o id do alvo mudam no sítio e saem do mapa
      if (const int still = storyIndex(target); still >= 0) dropStory(static_cast<std::size_t>(still));  // o NCS não a reenviou
      const int position = nextId.empty() || storyIndex(nextId) < 0 ? static_cast<int>(state.stories.size()) : storyIndex(nextId);
      state.stories.insert(state.stories.begin() + position, std::make_move_iterator(add.begin()), std::make_move_iterator(add.end()));
      break;
    }
    case MosKind::RoStoryDelete:
      for (const std::string& id : message.storyIDs)
        if (const int at = storyIndex(id); at >= 0) dropStory(static_cast<std::size_t>(at));
      break;
    case MosKind::RoStoryMove: {
      if (message.storyIDs.empty()) fail(400, "falta o storyID da história a mover");
      const std::size_t from = needStory(message.storyIDs.front());
      StoryState moved = std::move(state.stories[from]);
      state.stories.erase(state.stories.begin() + static_cast<std::ptrdiff_t>(from));
      const int before = message.storyIDs.size() > 1 && !message.storyIDs[1].empty() ? storyIndex(message.storyIDs[1]) : -1;
      state.stories.insert(before >= 0 ? state.stories.begin() + before : state.stories.end(), std::move(moved));
      break;
    }
    case MosKind::RoStorySwap: {
      if (message.storyIDs.size() < 2) fail(400, "faltam os dois storyID a trocar");
      std::swap(state.stories[needStory(message.storyIDs[0])], state.stories[needStory(message.storyIDs[1])]);
      break;
    }
    case MosKind::RoItemInsert:
    case MosKind::RoItemReplace:
    case MosKind::RoItemDelete: {
      StoryState& story = state.stories[needStory(message.storyID)];
      const auto itemIndex = [&](const std::string& id) -> int {
        for (std::size_t i = 0; i < story.items.size(); i++)
          if (story.items[i].mosId == id) return static_cast<int>(i);
        return -1;
      };
      if (message.kind == MosKind::RoItemInsert) {
        const int before = message.itemIDs.empty() || message.itemIDs.front().empty() ? -1 : itemIndex(message.itemIDs.front());
        if (before < 0 && !message.itemIDs.empty() && !message.itemIDs.front().empty()) fail(404, "o item \"" + message.itemIDs.front() + "\" não existe nesta história");
        spliceItems(rundown, story, before < 0 ? story.items.size() : static_cast<std::size_t>(before), 0, message.items);
      } else if (message.kind == MosKind::RoItemReplace) {
        if (message.itemIDs.empty()) fail(400, "falta o itemID do item a substituir");
        const int at = itemIndex(message.itemIDs.front());
        if (at < 0) fail(404, "o item \"" + message.itemIDs.front() + "\" não existe nesta história");
        spliceItems(rundown, story, static_cast<std::size_t>(at), 1, message.items);
      } else {
        for (const std::string& id : message.itemIDs) {
          const int at = itemIndex(id);
          if (at < 0) continue;
          spliceItems(rundown, story, static_cast<std::size_t>(at), 1, {});
        }
      }
      break;
    }
    default:
      fail(400, "mensagem MOS que não se aplica a um alinhamento");
  }
  syncOrder(rundown, state);
}

MosGateway::Outcome MosGateway::handle(std::string_view xml, std::string_view isoTime, std::string_view version) {
  Outcome outcome;
  MosMessage message;
  try {
    message = parseMosMessage(xml);
  } catch (const std::invalid_argument& e) {
    outcome.what = "mensagem ilegível";
    outcome.result = e.what();
    return outcome;
  }
  outcome.what = message.name + (message.roID.empty() ? std::string() : " " + message.roID);
  outcome.result = "ok";
  const std::string& own = config_.mosID;

  if (!config_.ncsIDs.empty() && std::find(config_.ncsIDs.begin(), config_.ncsIDs.end(), message.ncsID) == config_.ncsIDs.end()) {
    outcome.result = "o ncsID \"" + message.ncsID + "\" não está autorizado em mos.json";
    if (isRoMessage(message.kind)) outcome.reply = mosAckReply(message, own, outcome.result);
    return outcome;
  }

  switch (message.kind) {
    case MosKind::Heartbeat:
      outcome.reply = mosHeartbeatReply(message, own, isoTime);
      return outcome;
    case MosKind::ReqMachInfo:
      outcome.reply = mosMachInfoReply(message, own, version, isoTime);
      return outcome;
    case MosKind::Other:
      return outcome;  // as respostas do NCS às nossas mensagens
    case MosKind::Ignored:
      outcome.reply = mosAckReply(message, own, "OK");
      return outcome;
    case MosKind::Unsupported:
      outcome.result = "a mensagem " + message.name + " não é suportada";
      outcome.reply = mosAckReply(message, own, outcome.result);
      return outcome;
    default:
      break;
  }

  try {
    if (message.roID.empty()) fail(400, "a mensagem " + message.name + " não traz roID");
    const std::string project = ensureProject();
    const auto found = ros_.find(message.roID);
    const bool known = found != ros_.end() && store_.exists(project, found->second.rundown);
    if (message.kind == MosKind::RoDelete) {
      if (known) {
        const std::string rundownId = found->second.rundown;
        if (desk_.isOpen(project, rundownId)) desk_.changeRundown(project, rundownId, [](Rundown& r) { r.items.clear(); });  // o aberto não se apaga: fica vazio
        else store_.deleteRundown(project, rundownId);
        outcome.changed = true;
      }
      ros_.erase(message.roID);
      saveState();
    } else {
      const bool creating = message.kind == MosKind::RoCreate || message.kind == MosKind::RoReplace;
      if (!known && !creating) fail(404, "o alinhamento \"" + message.roID + "\" não existe: envie primeiro um roCreate");
      RoState state = known ? found->second : RoState{};
      if (!known) {
        state = RoState{};
        const std::string name = clip(message.roSlug.empty() ? message.roID : message.roSlug, kMaxNameBytes);
        state.rundown = store_.createRundown(project, name);
      }
      try {
        desk_.changeRundown(project, state.rundown, [&](Rundown& rundown) { apply(message, rundown, state); });
      } catch (...) {
        if (!known) store_.deleteRundown(project, state.rundown);  // um alinhamento que não se conseguiu encher não fica vazio à vista
        throw;
      }
      ros_[message.roID] = std::move(state);
      saveState();
      outcome.changed = true;
    }
    outcome.reply = mosAckReply(message, own, "OK");
  } catch (const RundownError& e) {
    outcome.result = e.what();
    outcome.reply = mosAckReply(message, own, e.what());
  }
  return outcome;
}

std::string MosGateway::statusJson() const {
  Json ros = Json::array();
  for (const auto& [id, state] : ros_) {
    std::size_t items = 0;
    for (const StoryState& story : state.stories) items += story.items.size();
    ros.push_back({{"roID", id}, {"slug", state.slug}, {"rundown", state.rundown}, {"stories", state.stories.size()}, {"items", items}});
  }
  return Json{{"project", project_}, {"ros", std::move(ros)}}.dump(-1, ' ', false, Json::error_handler_t::replace);
}

void MosGateway::saveState() const {
  Json ros = Json::object();
  for (const auto& [id, state] : ros_) {
    Json stories = Json::array();
    for (const StoryState& story : state.stories) {
      Json items = Json::array();
      for (const ItemRef& ref : story.items) items.push_back({ref.mosId, ref.rundownId, ref.scene});
      stories.push_back({{"id", story.id}, {"slug", story.slug}, {"items", std::move(items)}});
    }
    ros[id] = {{"slug", state.slug}, {"rundown", state.rundown}, {"stories", std::move(stories)}};
  }
  const Json root = {{"version", 1}, {"project", project_}, {"ros", std::move(ros)}};
  std::error_code ignored;
  std::filesystem::create_directories(stateFile_.parent_path(), ignored);
  const std::filesystem::path temporary = stateFile_.string() + ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out << root.dump(1, ' ', false, Json::error_handler_t::replace);
    if (!out) return;
  }
  std::filesystem::rename(temporary, stateFile_, ignored);
}

void MosGateway::loadState() {
  std::ifstream in(stateFile_, std::ios::binary);
  if (!in) return;
  std::ostringstream all;
  all << in.rdbuf();
  const Json root = Json::parse(all.str(), nullptr, /*allow_exceptions=*/false);
  if (!root.is_object()) return;
  const auto text = [](const Json& object, const char* key) -> std::string {
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
  };
  project_ = text(root, "project");
  const auto ros = root.find("ros");
  if (ros == root.end() || !ros->is_object()) return;
  for (const auto& [id, value] : ros->items()) {
    if (!value.is_object()) continue;
    RoState state{text(value, "slug"), text(value, "rundown"), {}};
    const auto stories = value.find("stories");
    if (stories != value.end() && stories->is_array())
      for (const Json& story : *stories) {
        if (!story.is_object()) continue;
        StoryState loaded{text(story, "id"), text(story, "slug"), {}};
        const auto items = story.find("items");
        if (items != story.end() && items->is_array())
          for (const Json& ref : *items)
            if (ref.is_array() && ref.size() == 3 && ref[0].is_string() && ref[1].is_string() && ref[2].is_string())
              loaded.items.push_back({ref[0].get<std::string>(), ref[1].get<std::string>(), ref[2].get<std::string>()});
        state.stories.push_back(std::move(loaded));
      }
    if (!state.rundown.empty()) ros_[id] = std::move(state);
  }
}

}  // namespace smartcg
