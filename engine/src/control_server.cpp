#include "control_server.h"

#include <nlohmann/json.hpp>
#include <smartcg/core/preset_library.h>
#include <smartcg/core/protocol.h>
#include <smartcg/core/scene_json.h>
#include <smartcg/core/scene_store.h>
#include <smartcg/outputs/display_output.h>
#include <smartcg/render/strings.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QList>
#include <QTimer>
#include <QWebSocket>
#include <QWebSocketServer>

#include <algorithm>
#include <memory>
#include <string>

#include "http_server.h"
#include "journal_writer.h"
#include "log.h"
#include "media_service.h"
#include "output_factory.h"

namespace smartcg {
namespace {

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

std::string dump(const ordered_json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }

HttpReply jsonReply(const std::string& body, int status = 200) { return {status, "application/json", QByteArray::fromStdString(body)}; }

}  // namespace

struct ControlServer::Impl {
  HttpServer http;
  QWebSocketServer sockets{QStringLiteral("Smart CG Pro"), QWebSocketServer::NonSecureMode};
  QList<QWebSocket*> clients;
  QTimer broadcastTimer;
  QElapsedTimer sinceBroadcast;
  std::uint64_t broadcastVersion = ~0ull;

  FrameLoop* loop = nullptr;
  OutputsManager* outputsManager = nullptr;
  SceneLibrary* library = nullptr;
  PlayoutDirector* director = nullptr;
  RundownService* rundown = nullptr;
  LinksService* links = nullptr;
  MosService* mos = nullptr;
  InputService* input = nullptr;
  DataService* data = nullptr;
  PresetLibrary* presets = nullptr;
  std::unique_ptr<SceneStore> sceneStore;  // as cenas do lado de quem as edita
  std::unique_ptr<MediaImporter> importer;  // as importações de vídeo, uma de cada vez e fora do fio do ar
  std::uint64_t rundownRevision = 0;  // a do último alinhamento enviado pelo WebSocket
  std::filesystem::path settingsFile;

  std::string stateEvent() const {
    // O mesmo objeto de /api/state, com "event" à cabeça.
    std::string text = statusJson(loop->status());
    text.insert(1, "\"event\":\"state\",");
    return text;
  }

  std::string rundownEvent() const {
    std::string text = rundown->desk().json(rundown->now());
    text.insert(1, "\"event\":\"rundown\",");
    return text;
  }

  // O alinhamento segue para quem está ligado sempre que muda (por um pedido ou pelo tempo: um item que saiu).
  void broadcastRundown() {
    if (!rundown || rundown->desk().revision() == rundownRevision) return;
    rundownRevision = rundown->desk().revision();
    if (clients.isEmpty()) return;
    const QString message = QString::fromStdString(rundownEvent());
    for (QWebSocket* client : clients) client->sendTextMessage(message);
  }

  void broadcast() {
    if (!loop) return;
    broadcastRundown();
    const std::uint64_t version = loop->stateVersion();
    if (version == broadcastVersion && sinceBroadcast.isValid() && sinceBroadcast.elapsed() < 500) return;
    broadcastVersion = version;
    sinceBroadcast.restart();
    if (clients.isEmpty()) return;
    const QString message = QString::fromStdString(stateEvent());
    for (QWebSocket* client : clients) client->sendTextMessage(message);
  }

  HttpReply playout(const HttpRequest& request);
  HttpReply scenes();
  HttpReply presetList();
  HttpReply displays();
  HttpReply outputs(const HttpRequest& request);
  HttpReply scope(const HttpRequest& request);
  HttpReply image(const HttpRequest& request, int source);
  HttpReply editor(const HttpRequest& request);
  HttpReply sceneCommand(const HttpRequest& request);
  HttpReply sceneText(const HttpRequest& request);
  HttpReply rundownCommand(const HttpRequest& request, bool projects);
  HttpReply linksCommand(const HttpRequest& request);
  HttpReply mosCommand(const HttpRequest& request);
  HttpReply dataCommand(const HttpRequest& request);
  HttpReply mediaCommand(const HttpRequest& request);
  HttpReply mediaJobs();
};

HttpReply ControlServer::Impl::playout(const HttpRequest& request) {
  try {
    const PlayoutRequest playout = parsePlayout(request.body, 20);
    PlayoutResult result;
    switch (playout.kind) {
      case PlayoutRequest::Kind::Play:
        result = director->play(playout.scene, playout.layer, playout.fields);
        break;
      case PlayoutRequest::Kind::Stop:
        result = director->stop(playout.layer);
        break;
      case PlayoutRequest::Kind::Update:
        result = director->update(playout.layer, playout.fields);
        break;
    }
    if (result.status != 200) return httpError(result.status, result.error);
    // Um grafismo posto por aqui ocupa a camada: o item do alinhamento que lá estava deixa de estar no ar.
    if (playout.kind == PlayoutRequest::Kind::Play) rundown->desk().playedOutside(result.layer);
    return jsonReply(dump({{"ok", true}, {"layer", result.layer}}));
  } catch (const ProtocolError& e) {
    return httpError(e.status, e.what());
  }
}

// GET /api/presets: os presets que se podem escolher para uma cena nova, com a cena inteira para o Studio desenhar a miniatura.
HttpReply ControlServer::Impl::presetList() {
  ordered_json list = ordered_json::array();
  for (const PresetInfo& preset : presets->list()) {
    try {
      const std::string text = presets->read(preset.id);
      const Scene scene = parseScene(text);
      ordered_json fields = ordered_json::array();
      for (const Field& field : scene.fields)
        fields.push_back({{"id", field.id}, {"title", field.title}, {"type", field.type}, {"default", field.defaultValue}});
      const ordered_json parsed = ordered_json::parse(text, nullptr, /*allow_exceptions=*/false);
      if (parsed.is_discarded()) continue;
      list.push_back({{"id", preset.id}, {"name", preset.name}, {"category", preset.category}, {"description", preset.description},
                      {"width", preset.width}, {"height", preset.height}, {"user", preset.user}, {"fields", std::move(fields)}, {"scene", parsed}});
    } catch (const std::exception&) {
      continue;  // um preset que mudou ou desapareceu entretanto não se oferece
    }
  }
  return jsonReply(dump({{"presets", std::move(list)}}));
}

HttpReply ControlServer::Impl::scenes() {
  ordered_json list = ordered_json::array();
  for (const std::string& id : library->ids()) {
    try {
      const auto scene = library->load(id);
      if (!scene) continue;
      ordered_json fields = ordered_json::array();
      for (const Field& field : scene->fields)
        fields.push_back({{"id", field.id}, {"title", field.title}, {"type", field.type}, {"default", field.defaultValue}});
      list.push_back({{"id", id}, {"name", scene->name}, {"defaultLayer", scene->defaultLayer}, {"width", scene->width}, {"height", scene->height},
                      {"fields", std::move(fields)}});
    } catch (const SceneError& e) {
      // Uma cena com erros aparece na lista, marcada, para o operador saber porque não a pode usar.
      list.push_back({{"id", id}, {"name", id}, {"defaultLayer", 10}, {"fields", ordered_json::array()}, {"error", e.what()}});
    }
  }
  return jsonReply(dump({{"scenes", std::move(list)}}));
}

HttpReply ControlServer::Impl::displays() {
  ordered_json list = ordered_json::array();
  for (const DisplayInfo& display : listDisplays())
    list.push_back({{"index", display.index},   {"name", narrow(display.name)},   {"x", display.x},
                    {"y", display.y},           {"width", display.width},         {"height", display.height},
                    {"refreshHz", display.refreshHz}, {"primary", display.primary}});
  return jsonReply(dump({{"displays", std::move(list)}}));
}

HttpReply ControlServer::Impl::outputs(const HttpRequest& request) {
  const json root = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded() || !root.is_object() || !root.contains("outputs") || !root["outputs"].is_array())
    return httpError(400, "o pedido tem de ser {\"outputs\":[{\"display\":1,\"content\":\"fill\"}]}");

  // Valida tudo antes de mexer nas saídas atuais.
  const std::vector<DisplayInfo> known = listDisplays();
  SdiDevices cards;
  bool cardsListed = false;
  std::vector<EngineConfig::OutputSpec> specs;
  for (const json& entry : root["outputs"]) {
    EngineConfig::OutputSpec spec;
    if (entry.is_object() && entry.contains("sdi")) {
      if (!cardsListed) {
        cards = outputsManager->sdi().list ? outputsManager->sdi().list() : SdiDevices{};
        cardsListed = true;
      }
      const std::string problem = parseSdiEntry(entry, cards, spec.sdiSpec);
      if (!problem.empty()) return httpError(422, problem);
      spec.sdi = true;
      for (const EngineConfig::OutputSpec& other : specs)
        if (other.sdi && other.sdiSpec.device == spec.sdiSpec.device)
          return httpError(422, "a placa SDI " + std::to_string(spec.sdiSpec.device) + " está repetida");
      specs.push_back(spec);
      continue;
    }
    if (!entry.is_object() || !entry.contains("display") || !entry["display"].is_number_integer())
      return httpError(400, "cada saída precisa de \"display\" (número do ecrã) e \"content\", ou de \"sdi\" (número da placa) e \"format\"");
    spec.display = entry["display"].get<int>();
    bool exists = false;
    for (const DisplayInfo& display : known) exists = exists || display.index == spec.display;
    if (!exists) return httpError(422, "o ecrã " + std::to_string(spec.display) + " não existe");
    if (entry.contains("content") && !entry["content"].is_string()) return httpError(400, "\"content\" tem de ser texto");
    try {
      spec.content = contentFromName(entry.value("content", std::string("fill")));
    } catch (const std::invalid_argument& e) {
      return httpError(422, e.what());
    }
    if (const std::string problem = parseColorFields(entry, spec.color); !problem.empty()) return httpError(422, problem);
    for (const EngineConfig::OutputSpec& other : specs)
      if (!other.sdi && other.display == spec.display) return httpError(422, "o ecrã " + std::to_string(spec.display) + " está repetido");
    specs.push_back(spec);
  }

  // As saídas que não mudam ficam como estão; as outras trocam-se entre dois frames.
  const OutputsManager::Result result = outputsManager->apply(specs);
  if (result.status != 200) return httpError(result.status, result.error);
  if (!saveOutputs(settingsFile, specs)) logLine("não consegui gravar as saídas em definicoes.json");
  logLine("saídas aplicadas: " + std::to_string(specs.size()));
  return jsonReply(dump({{"ok", true}}));
}

// POST /api/rundown e POST /api/projects: a mesa valida, executa e diz o código de erro.
HttpReply ControlServer::Impl::rundownCommand(const HttpRequest& request, bool projects) {
  try {
    const std::string reply = projects ? rundown->desk().projectsCommand(request.body, rundown->now())
                                       : rundown->desk().command(request.body, rundown->now());
    rundown->saveSession();
    return jsonReply(reply);
  } catch (const RundownError& e) {
    return httpError(e.status(), e.what());
  } catch (const std::exception& e) {
    // Nada do que a mesa faz devia chegar aqui; se chegar, o motor responde e continua no ar.
    logLine(std::string("erro inesperado num pedido ao alinhamento: ") + e.what());
    return httpError(500, "o motor não conseguiu cumprir o pedido");
  }
}

// POST /api/links: {"command":"reload"} volta a ler ligacoes.json e reabre os leitores. Responde com o estado.
HttpReply ControlServer::Impl::linksCommand(const HttpRequest& request) {
  try {
    const json body = json::parse(request.body);
    if (!body.is_object() || body.value("command", std::string()) != "reload") return httpError(400, "o único comando é \"reload\"");
    links->reload();
    return jsonReply(links->statusJson());
  } catch (const json::exception&) {
    return httpError(400, "o pedido não é JSON válido");
  }
}

// POST /api/mos: {"command":"reload"} volta a ler mos.json e reabre as portas. Responde com o estado.
HttpReply ControlServer::Impl::mosCommand(const HttpRequest& request) {
  try {
    const json body = json::parse(request.body);
    if (!body.is_object() || body.value("command", std::string()) != "reload") return httpError(400, "o único comando é \"reload\"");
    mos->reload();
    return jsonReply(mos->statusJson());
  } catch (const json::exception&) {
    return httpError(400, "o pedido não é JSON válido");
  }
}

// GET /api/media: se há ffmpeg e as importações (as últimas 50), da mais antiga para a mais recente.
HttpReply ControlServer::Impl::mediaJobs() {
  ordered_json list = ordered_json::array();
  for (const ImportJob& job : importer->jobs())
    list.push_back({{"id", job.id}, {"scene", job.scene}, {"input", job.input}, {"state", importStateName(job.state)}, {"output", job.output}, {"message", job.message}});
  return jsonReply(dump({{"ffmpeg", !ffmpegProgram().isEmpty()}, {"jobs", std::move(list)}}));
}

// POST /api/media: {"scene":"id","file":"C:/videos/stinger.mov"} converte o vídeo para HAP Alpha em <cena>/media/.
// A resposta traz o número da tarefa; o resultado vê-se em GET /api/media. O ficheiro importado usa-se num nó "video".
HttpReply ControlServer::Impl::mediaCommand(const HttpRequest& request) {
  const json body = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
  if (body.is_discarded() || !body.is_object() || !body.value("scene", json()).is_string() || !body.value("file", json()).is_string())
    return httpError(400, "o pedido tem de ter \"scene\" (o id da cena) e \"file\" (o vídeo a importar)");
  const std::string scene = body["scene"].get<std::string>();
  const auto ids = library->ids();
  if (std::find(ids.begin(), ids.end(), scene) == ids.end()) return httpError(404, "não há nenhuma cena com o id \"" + scene + "\"");
  try {
    const int job = importer->submit(scene, library->dirOf(scene), std::filesystem::path(widen(body["file"].get<std::string>())));
    return jsonReply(dump({{"ok", true}, {"job", job}}));
  } catch (const MediaError& e) {
    return httpError(400, e.what());
  }
}

// POST /api/data: {"command":"reload"} volta a ler fontes.json; {"command":"refresh","source":"id"} lê já uma fonte (ou todas).
HttpReply ControlServer::Impl::dataCommand(const HttpRequest& request) {
  try {
    const json body = json::parse(request.body);
    const std::string command = body.is_object() ? body.value("command", std::string()) : std::string();
    if (command == "reload") {
      data->reload();
    } else if (command == "refresh") {
      const json source = body.value("source", json(""));
      if (!source.is_string()) return httpError(400, "\"source\" tem de ser o id de uma fonte");
      if (!data->refresh(source.get<std::string>())) return httpError(404, "não há nenhuma fonte com esse id");
    } else {
      return httpError(400, "os comandos são \"reload\" e \"refresh\"");
    }
    rundown->saveSession();
    return jsonReply(data->statusJson(false));
  } catch (const json::exception&) {
    return httpError(400, "o pedido não é JSON válido");
  }
}

// POST /api/editor: o palco do editor. {"command":"show","id":…,"scene":{…},"fields":{…},"segment":"in|hold|out","t":0.2}
// ou {"command":"clear"}. Responde com a caixa de cada nó.
HttpReply ControlServer::Impl::editor(const HttpRequest& request) {
  const json body = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
  if (body.is_discarded() || !body.is_object() || !body.value("command", json()).is_string()) return httpError(400, "o pedido tem de ter \"command\"");
  const std::string command = body["command"].get<std::string>();
  EditorResult result;
  if (command == "clear") {
    result = director->editor({}, {}, {}, 1, 0);
  } else if (command == "show") {
    if (!body.value("id", json()).is_string() || !body.value("scene", json()).is_object()) return httpError(400, "faltam \"id\" e \"scene\" no pedido");
    FieldValues fields;
    if (const auto it = body.find("fields"); it != body.end()) {
      if (!it->is_object()) return httpError(400, "\"fields\" tem de ser um objeto com os textos dos campos");
      for (const auto& [field, value] : it->items())
        if (value.is_string()) fields[field] = value.get<std::string>();
    }
    const std::string segmentName = body.value("segment", json("hold")).is_string() ? body.value("segment", std::string("hold")) : std::string();
    const int segment = segmentName == "in" ? 0 : segmentName == "hold" ? 1 : segmentName == "out" ? 2 : -1;
    if (segment < 0) return httpError(400, "\"segment\" tem de ser \"in\", \"hold\" ou \"out\"");
    const json t = body.value("t", json(0.0));
    if (!t.is_number() || !(t.get<double>() >= 0) || t.get<double>() > 3600) return httpError(400, "\"t\" tem de ser um número de segundos, de 0 a 3600");
    result = director->editor(body["id"].get<std::string>(), body["scene"].dump(-1, ' ', false, json::error_handler_t::replace), fields, segment, t.get<double>());
  } else {
    return httpError(400, "não conheço o comando \"" + command + "\"");
  }
  if (result.status != 200) return httpError(result.status, result.error);
  ordered_json nodes = ordered_json::array();
  for (const NodeBox& box : result.boxes) nodes.push_back({{"id", box.id}, {"x", box.x}, {"y", box.y}, {"width", box.width}, {"height", box.height}});
  return jsonReply(dump({{"ok", true}, {"width", result.width}, {"height", result.height}, {"nodes", std::move(nodes)}}));
}

// POST /api/scenes: criar, gravar, mudar o nome, duplicar e apagar cenas.
HttpReply ControlServer::Impl::sceneCommand(const HttpRequest& request) {
  const json body = json::parse(request.body, nullptr, /*allow_exceptions=*/false);
  if (body.is_discarded() || !body.is_object() || !body.value("command", json()).is_string()) return httpError(400, "o pedido tem de ter \"command\"");
  const std::string command = body["command"].get<std::string>();
  const auto text = [&](const char* key) -> std::string {
    const json value = body.value(key, json());
    if (!value.is_string()) throw RundownError(400, std::string("falta \"") + key + "\" no pedido");
    return value.get<std::string>();
  };
  try {
    ordered_json reply = {{"ok", true}};
    std::string changed;
    if (command == "create" && body.contains("preset")) {
      if (!body["preset"].is_string()) throw RundownError(400, "\"preset\" tem de ser o id de um preset");
      const std::string presetName = body.contains("name") ? text("name") : std::string();  // sem nome, a cena fica com o do preset
      changed = sceneStore->createFromPreset(presets->dirOf(body["preset"].get<std::string>()), presetName);
      reply["id"] = changed;
    } else if (command == "create") {
      const json width = body.value("width", json(loop->status().width)), height = body.value("height", json(loop->status().height));
      if (!width.is_number_integer() || !height.is_number_integer()) throw RundownError(400, "\"width\" e \"height\" têm de ser números inteiros");
      changed = sceneStore->create(text("name"), static_cast<int>(std::clamp<long long>(width.get<long long>(), -1, 100000)),
                                   static_cast<int>(std::clamp<long long>(height.get<long long>(), -1, 100000)));
      reply["id"] = changed;
    } else if (command == "save") {
      if (!body.value("scene", json()).is_object()) throw RundownError(400, "falta \"scene\" no pedido");
      changed = text("id");
      sceneStore->save(changed, body["scene"].dump(-1, ' ', false, json::error_handler_t::replace));
    } else if (command == "rename") {
      changed = text("id");
      sceneStore->rename(changed, text("name"));
    } else if (command == "duplicate") {
      changed = sceneStore->duplicate(text("id"));
      reply["id"] = changed;
    } else if (command == "delete") {
      changed = text("id");
      sceneStore->remove(changed);
    } else {
      throw RundownError(400, "não conheço o comando \"" + command + "\"");
    }
    // Quem tem um item desta cena na antevisão vê-a como ficou; o alinhamento segue outra vez para o Studio.
    rundown->desk().sceneChanged(changed);
    return jsonReply(dump(reply));
  } catch (const RundownError& e) {
    return httpError(e.status(), e.what());
  } catch (const std::exception& e) {
    logLine(std::string("erro inesperado num pedido às cenas: ") + e.what());
    return httpError(500, "o motor não conseguiu cumprir o pedido");
  }
}

// GET /api/scene?id=…: o scene.json tal como está gravado, com tudo o que o editor lá guardou.
HttpReply ControlServer::Impl::sceneText(const HttpRequest& request) {
  try {
    return jsonReply(sceneStore->read(httpQueryValue(request.query, "id")));
  } catch (const RundownError& e) {
    return httpError(e.status(), e.what());
  }
}

HttpReply ControlServer::Impl::image(const HttpRequest& request, int source) {
  int width = 480;
  try {
    const std::string asked = httpQueryValue(request.query, "width");
    if (!asked.empty()) width = std::stoi(asked);
  } catch (const std::exception&) {
    width = 480;
  }
  const std::vector<std::uint8_t> png = source == 2 ? loop->editorPng(width) : source == 1 ? loop->previewPng(width) : loop->programPng(width);
  if (png.empty()) return httpError(503, "não consegui obter a imagem");
  return {200, "image/png", QByteArray(reinterpret_cast<const char*>(png.data()), static_cast<qsizetype>(png.size()))};
}

// GET /api/scope.png?mode=waveform|parade|vector&width=640: um osciloscópio do programa.
HttpReply ControlServer::Impl::scope(const HttpRequest& request) {
  ScopeMode mode = ScopeMode::Waveform;
  const std::string asked = httpQueryValue(request.query, "mode");
  if (!asked.empty()) {
    try {
      mode = scopeModeFromName(asked);
    } catch (const std::invalid_argument& e) {
      return httpError(400, e.what());
    }
  }
  int width = 640;
  try {
    const std::string wide = httpQueryValue(request.query, "width");
    if (!wide.empty()) width = std::stoi(wide);
  } catch (const std::exception&) {
    width = 640;
  }
  const std::vector<std::uint8_t> png = loop->scopePng(mode, width);
  if (png.empty()) return httpError(503, "não consegui obter a imagem");
  return {200, "image/png", QByteArray(reinterpret_cast<const char*>(png.data()), static_cast<qsizetype>(png.size()))};
}

ControlServer::ControlServer() : impl_(std::make_unique<Impl>()) {}

ControlServer::~ControlServer() {
  for (QWebSocket* client : impl_->clients) client->disconnect();
  qDeleteAll(impl_->clients);
}

bool ControlServer::listen(int port, QString* error) {
  QString reason;
  if (!impl_->http.listen(port, &reason)) {
    if (error) *error = QStringLiteral("a porta %1 já está em uso (%2)").arg(port).arg(reason);
    return false;
  }
  if (!impl_->sockets.listen(QHostAddress::LocalHost, static_cast<quint16>(port + 1))) {
    if (error) *error = QStringLiteral("a porta %1 já está em uso (%2)").arg(port + 1).arg(impl_->sockets.errorString());
    return false;
  }
  return true;
}

void ControlServer::attach(FrameLoop& loop, SceneLibrary& library, PlayoutDirector& director, OutputsManager& outputs, RundownService& rundown,
                           PresetLibrary& presets, const std::filesystem::path& workspace, LinksService& links, DataService& data, MosService& mos, InputService& input) {
  Impl* s = impl_.get();
  s->links = &links;
  s->mos = &mos;
  s->input = &input;
  s->data = &data;
  s->outputsManager = &outputs;
  s->loop = &loop;
  s->library = &library;
  s->director = &director;
  s->rundown = &rundown;
  s->presets = &presets;
  s->sceneStore = std::make_unique<SceneStore>(workspace, [](const std::filesystem::path& file, const std::string& content) { return writeFileAtomically(file, content); });
  s->settingsFile = workspace / "definicoes.json";
  s->importer = makeMediaImporter();

  s->http.route("GET", "/api/state", [s](const HttpRequest&) { return jsonReply(statusJson(s->loop->status())); });
  s->http.route("GET", "/api/scenes", [s](const HttpRequest&) { return s->scenes(); });
  s->http.route("GET", "/api/presets", [s](const HttpRequest&) { return s->presetList(); });
  s->http.route("GET", "/api/displays", [s](const HttpRequest&) { return s->displays(); });
  s->http.route("GET", "/api/sdi", [s](const HttpRequest&) {
    const SdiBackend& sdi = s->outputsManager->sdi();
    return jsonReply(sdiDevicesJson(sdi.list ? sdi.list() : SdiDevices{}));
  });
  s->http.route("GET", "/api/program.png", [s](const HttpRequest& request) { return s->image(request, 0); });
  s->http.route("GET", "/api/preview.png", [s](const HttpRequest& request) { return s->image(request, 1); });
  s->http.route("GET", "/api/scope.png", [s](const HttpRequest& request) { return s->scope(request); });
  s->http.route("GET", "/api/editor.png", [s](const HttpRequest& request) { return s->image(request, 2); });
  s->http.route("POST", "/api/editor", [s](const HttpRequest& request) { return s->editor(request); });
  s->http.route("POST", "/api/scenes", [s](const HttpRequest& request) { return s->sceneCommand(request); });
  s->http.route("GET", "/api/scene", [s](const HttpRequest& request) { return s->sceneText(request); });
  s->http.route("GET", "/api/rundown", [s](const HttpRequest&) { return jsonReply(s->rundown->desk().json(s->rundown->now())); });
  s->http.route("POST", "/api/rundown", [s](const HttpRequest& request) { return s->rundownCommand(request, false); });
  s->http.route("GET", "/api/links", [s](const HttpRequest&) { return jsonReply(s->links->statusJson()); });
  s->http.route("POST", "/api/links", [s](const HttpRequest& request) { return s->linksCommand(request); });
  s->http.route("GET", "/api/input", [s](const HttpRequest&) { return jsonReply(s->input->json()); });
  s->http.route("POST", "/api/input", [s](const HttpRequest& request) {
    const InputService::Result result = s->input->apply(request.body);
    if (result.status != 200) return httpError(result.status, result.error);
    return jsonReply(s->input->json());
  });
  s->http.route("GET", "/api/mos", [s](const HttpRequest&) { return jsonReply(s->mos->statusJson()); });
  s->http.route("POST", "/api/mos", [s](const HttpRequest& request) { return s->mosCommand(request); });
  s->http.route("GET", "/api/data", [s](const HttpRequest& request) {
    return jsonReply(s->data->statusJson(httpQueryValue(request.query, "values") == "1"));
  });
  s->http.route("POST", "/api/data", [s](const HttpRequest& request) { return s->dataCommand(request); });
  s->http.route("GET", "/api/media", [s](const HttpRequest&) { return s->mediaJobs(); });
  s->http.route("POST", "/api/media", [s](const HttpRequest& request) { return s->mediaCommand(request); });
  s->http.route("GET", "/api/projects", [s](const HttpRequest&) { return jsonReply(s->rundown->desk().projectsJson()); });
  s->http.route("POST", "/api/projects", [s](const HttpRequest& request) { return s->rundownCommand(request, true); });
  s->http.route("POST", "/api/playout", [s](const HttpRequest& request) { return s->playout(request); });
  s->http.route("GET", "/api/outputs", [s](const HttpRequest&) {
    const json body = {{"outputs", outputsJson(s->outputsManager->applied())}};
    return jsonReply(body.dump(-1, ' ', false, json::error_handler_t::replace));
  });
  s->http.route("POST", "/api/outputs", [s](const HttpRequest& request) { return s->outputs(request); });
  s->http.route("POST", "/api/clear", [s](const HttpRequest&) {
    const PlayoutResult result = s->director->clearAll();
    if (result.status != 200) return httpError(result.status, result.error);
    s->rundown->desk().clearedOutside();
    return jsonReply(dump({{"ok", true}}));
  });
  s->http.route("POST", "/api/shutdown", [](const HttpRequest&) {
    logLine("fecho pedido pela API");
    QTimer::singleShot(100, qApp, [] { QCoreApplication::exit(0); });  // dá tempo à resposta de sair
    return jsonReply(dump({{"ok", true}}));
  });

  QObject::connect(&s->sockets, &QWebSocketServer::newConnection, &s->sockets, [s] {
    while (QWebSocket* client = s->sockets.nextPendingConnection()) {
      s->clients.append(client);
      QObject::connect(client, &QWebSocket::disconnected, client, [s, client] {
        s->clients.removeAll(client);
        client->deleteLater();
      });
      client->sendTextMessage(QString::fromStdString(s->stateEvent()));
      client->sendTextMessage(QString::fromStdString(s->rundownEvent()));
    }
  });
  QObject::connect(&s->broadcastTimer, &QTimer::timeout, &s->broadcastTimer, [s] { s->broadcast(); });
  s->broadcastTimer.start(40);
}

}  // namespace smartcg
