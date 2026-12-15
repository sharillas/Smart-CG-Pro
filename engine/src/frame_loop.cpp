#include "frame_loop.h"

#include <smartcg/core/journal.h>
#include <smartcg/core/version.h>
#include <smartcg/outputs/null_output.h>
#include <smartcg/render/readback.h>
#include <smartcg/render/scene_renderer.h>
#include <smartcg/render/strings.h>

#include <objbase.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <span>
#include <thread>

#include "log.h"
#include "monitor_feed.h"

namespace smartcg {
namespace {

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

constexpr int kLayers = 20;
constexpr std::size_t kQueueCapacity = 1024;
constexpr auto kMonitorInterval = std::chrono::milliseconds(38);  // o Programa segue para o monitor do Studio a 25 por segundo, no máximo
constexpr int kStatsEvery = 12;  // de quantos em quantos frames se atualizam os contadores das saídas no estado

const char* kindName(OutputKind kind) { return kind == OutputKind::Sdi ? "sdi" : kind == OutputKind::Display ? "display" : "clock"; }

const char* referenceName(Reference reference) {
  return reference == Reference::Locked ? "locked" : reference == Reference::Unlocked ? "unlocked" : "";
}

// O retrato de uma saída para o estado.
OutputInfo describe(const IOutput& output, bool lost) {
  const OutputStats stats = output.stats();
  OutputInfo info{output.name(), std::string(nameOf(output.content())), lost ? "perdida" : "ok", output.displayIndex()};
  info.kind = kindName(output.kind());
  info.format = output.format();
  info.reference = referenceName(stats.reference);
  info.device = output.deviceIndex();
  info.color = std::string(nameOf(output.color().space));
  info.range = std::string(nameOf(output.color().range));
  info.late = stats.late;
  info.dropped = stats.dropped;
  return info;
}

}  // namespace

struct FrameLoop::Impl {
  Impl(GpuDevice& g, int w, int h)
      : gpu(g), width(w), height(h), renderer(g, w, h), cueRenderer(g, w, h), stageRenderer(g, w, h), previewPass(g), stack(kLayers), cue(1), feed(g, w, h),
        queue(kQueueCapacity), fallback(kRate50) {
    scratch.reserve(kQueueCapacity);
    lastSeen.resize(kLayers);
    publishOutputs();
  }

  GpuDevice& gpu;
  const int width, height;

  // Só do fio de render (depois de start):
  SceneRenderer renderer;
  SceneRenderer cueRenderer;  // a antevisão tem a sua própria composição: nunca toca na do programa
  SceneRenderer stageRenderer;  // e o palco do editor tem outra
  OutputPass previewPass;
  LayerStack stack;
  LayerStack cue;             // uma só camada, sempre em permanência
  bool cueDirty = true;       // a antevisão mudou e tem de ser desenhada
  bool cueToFeed = false;     // a antevisão desenhada ainda não seguiu para o monitor
  LayerSlot stage{};          // o palco do editor: uma cena parada no instante pedido
  bool stageDirty = true, stageToFeed = false;
  MonitorFeed feed;
  Clock::time_point lastProgramCapture{}, lastCueCapture{};

  // A entrada SDI de fundo dos monitores. O ponteiro e a geração (sobe a cada troca) mudam com inputMutex;
  // o resto é só do fio de render.
  mutable std::mutex inputMutex;
  std::shared_ptr<ISdiInput> input;
  std::uint64_t inputGeneration = 0;
  std::uint64_t inputSeenGeneration = 0, inputSeenSequence = 0;
  SdiInputFrame inputFrame;
  ComPtr<ID3D11Texture2D> inputTexture;
  ComPtr<ID3D11ShaderResourceView> inputView;
  int inputWidth = 0, inputHeight = 0;
  ID3D11ShaderResourceView* uploadInput();  // o fundo a usar neste frame, ou nullptr se não há entrada com sinal
  std::vector<Command> scratch;
  std::vector<std::pair<LayerState, std::uint64_t>> lastSeen;  // estado e revisão publicados, por camada
  std::vector<char> lastLost;                                   // saída perdida, como foi publicado
  IOutput* lastMaster = nullptr;
  std::uint64_t lastMasterDropped = 0;

  CommandQueue queue;

  // Saídas: as ativas são do fio de render; a troca passa por `pending` e `retired`.
  std::mutex outputsMutex;
  std::condition_variable outputsSwapped;
  std::vector<std::unique_ptr<IOutput>> active, pending, retired;
  std::function<bool(const IOutput&)> pendingKeep;  // das ativas, as que ficam na troca
  bool hasPending = false;
  bool outputsChanged = true;
  NullOutput fallback;

  std::thread thread;
  std::atomic<bool> running{false}, deviceLost{false};

  // O que os outros fios podem ler.
  mutable std::mutex snapshotMutex;
  std::vector<LayerInfo> layers;
  std::vector<OutputInfo> outputInfos;
  std::vector<std::string> outputProblems;
  std::string journal;
  std::atomic<std::uint64_t> stateVersion{0}, delivered{0}, dropped{0};
  std::condition_variable firstSnapshot;  // avisa quando o primeiro retrato (estado e diário) fica publicado
  bool snapshotReady = false;             // com snapshotMutex
  std::atomic<double> fps{0}, renderMs{0};

  // Antevisão do programa, pedida por outro fio e servida entre frames sem parar o render.
  enum class Preview { Idle, Requested, Copying, Ready };
  std::mutex previewCallers;  // um pedido de cada vez
  std::mutex previewMutex;
  std::condition_variable previewDone;
  Preview preview = Preview::Idle;
  int previewWidth = 0, previewHeight = 0;
  int previewSource = 0;      // de onde é o pedido: 0 programa, 1 antevisão, 2 palco do editor, 3 programa sem xadrez (para os osciloscópios)
  std::vector<std::uint8_t> previewPixels;
  ComPtr<ID3D11Texture2D> previewTarget, previewStaging;
  ComPtr<ID3D11RenderTargetView> previewView;
  int previewTargetWidth = 0, previewTargetHeight = 0;

  void run();
  void swapOutputs();
  void mergeOutputs();  // com outputsMutex
  void servePreview();
  void serveMonitors();
  void publishIfChanged();
  void publishOutputs();
  IOutput* pickMaster();
  void refreshOutputStats();
  int sinceStats = 0;
};

// Junta as saídas que ficam (pela ordem em que estavam) com as novas; as outras vão para `retired`.
void FrameLoop::Impl::mergeOutputs() {
  std::vector<std::unique_ptr<IOutput>> next;
  for (auto& output : active) {
    if (pendingKeep && pendingKeep(*output)) next.push_back(std::move(output));
    else retired.push_back(std::move(output));
  }
  for (auto& output : pending) next.push_back(std::move(output));
  active = std::move(next);
  pending.clear();
  pendingKeep = nullptr;
  outputsChanged = true;
}

void FrameLoop::Impl::swapOutputs() {
  const std::lock_guard lock(outputsMutex);
  if (!hasPending) return;
  mergeOutputs();
  // O estado fica certo antes de avisar quem pediu a troca: quem perguntar a seguir já vê as saídas novas.
  publishOutputs();
  outputsChanged = false;
  stateVersion++;
  hasPending = false;
  outputsSwapped.notify_all();
}

// Marca o ritmo a saída de maior prioridade que não esteja perdida (placa SDI, depois ecrã); em empate, a primeira.
IOutput* FrameLoop::Impl::pickMaster() {
  IOutput* best = nullptr;
  for (const auto& output : active)
    if (!output->lost() && (!best || output->clockPriority() > best->clockPriority())) best = output.get();
  return best ? best : &fallback;
}

// Leva para o estado os contadores e a referência das saídas, sem alocar: só mexe em números e em textos curtos.
void FrameLoop::Impl::refreshOutputStats() {
  bool referenceChanged = false;
  {
    const std::lock_guard lock(snapshotMutex);
    if (outputInfos.size() < active.size()) return;  // o retrato ainda não é destas saídas
    for (std::size_t i = 0; i < active.size(); i++) {
      const OutputStats stats = active[i]->stats();
      OutputInfo& info = outputInfos[i];
      info.late = stats.late;
      info.dropped = stats.dropped;
      const char* reference = referenceName(stats.reference);
      if (info.reference != reference) {
        info.reference = reference;
        referenceChanged = true;
      }
    }
  }
  if (referenceChanged) stateVersion++;
}

void FrameLoop::Impl::servePreview() {
  const std::lock_guard lock(previewMutex);
  ID3D11DeviceContext* context = gpu.context();
  if (preview == Preview::Requested) {
    if (previewTargetWidth != previewWidth || previewTargetHeight != previewHeight) {
      D3D11_TEXTURE2D_DESC desc{};
      desc.Width = static_cast<UINT>(previewWidth);
      desc.Height = static_cast<UINT>(previewHeight);
      desc.MipLevels = 1;
      desc.ArraySize = 1;
      desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
      desc.SampleDesc.Count = 1;
      desc.BindFlags = D3D11_BIND_RENDER_TARGET;
      D3D11_TEXTURE2D_DESC stagingDesc = desc;
      stagingDesc.Usage = D3D11_USAGE_STAGING;
      stagingDesc.BindFlags = 0;
      stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
      previewTarget.Reset();
      previewStaging.Reset();
      previewView.Reset();
      previewTargetWidth = previewTargetHeight = 0;
      if (FAILED(gpu.device()->CreateTexture2D(&desc, nullptr, &previewTarget)) ||
          FAILED(gpu.device()->CreateRenderTargetView(previewTarget.Get(), nullptr, &previewView)) ||
          FAILED(gpu.device()->CreateTexture2D(&stagingDesc, nullptr, &previewStaging))) {
        previewPixels.clear();
        preview = Preview::Ready;
        previewDone.notify_all();
        return;
      }
      previewTargetWidth = previewWidth;
      previewTargetHeight = previewHeight;
    }
    Compositor& source = previewSource == 2 ? stageRenderer.compositor() : previewSource == 1 ? cueRenderer.compositor() : renderer.compositor();
    previewPass.render(source.result(), previewView.Get(), previewWidth, previewHeight, previewSource == 3 ? OutputContent::Fill : OutputContent::Preview);
    context->CopyResource(previewStaging.Get(), previewTarget.Get());
    preview = Preview::Copying;
    return;
  }
  if (preview == Preview::Copying) {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = context->Map(previewStaging.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
    if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return;  // a gráfica ainda não acabou: tenta no frame seguinte
    if (SUCCEEDED(hr)) {
      const std::size_t rowBytes = static_cast<std::size_t>(previewWidth) * 4;
      previewPixels.resize(rowBytes * static_cast<std::size_t>(previewHeight));
      for (int y = 0; y < previewHeight; y++)
        std::memcpy(previewPixels.data() + static_cast<std::size_t>(y) * rowBytes,
                    static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch, rowBytes);
      context->Unmap(previewStaging.Get(), 0);
    } else {
      previewPixels.clear();
    }
    preview = Preview::Ready;
    previewDone.notify_all();
  }
}

// As imagens dos monitores do Studio: lê as que a gráfica já acabou de copiar e pede as seguintes.
void FrameLoop::Impl::serveMonitors() {
  feed.collect();
  const auto now = Clock::now();
  ID3D11ShaderResourceView* background = uploadInput();
  if (now - lastProgramCapture >= kMonitorInterval && !feed.busy(0)) {
    feed.capture(0, renderer.compositor().result(), background);
    lastProgramCapture = now;
  }
  // Com vídeo por baixo a antevisão mexe sempre; sem ele só quando muda.
  if ((cueToFeed || (background && now - lastCueCapture >= kMonitorInterval)) && !feed.busy(1)) {
    feed.capture(1, cueRenderer.compositor().result(), background);
    lastCueCapture = now;
    cueToFeed = false;
  }
  if (stageToFeed && !feed.busy(2)) {
    feed.capture(2, stageRenderer.compositor().result());
    stageToFeed = false;
  }
}

// Passa o último frame da entrada para a gráfica e devolve a textura; nullptr se não há entrada, ou se não chega sinal.
ID3D11ShaderResourceView* FrameLoop::Impl::uploadInput() {
  std::shared_ptr<ISdiInput> current;
  std::uint64_t generation;
  {
    const std::lock_guard lock(inputMutex);
    current = input;
    generation = inputGeneration;
  }
  if (generation != inputSeenGeneration) {  // outra entrada (ou nenhuma): o que havia da anterior já não serve
    inputSeenGeneration = generation;
    inputSeenSequence = 0;
    inputView.Reset();
    inputTexture.Reset();
    inputWidth = inputHeight = 0;
  }
  if (!current) return nullptr;
  if (current->copyLatest(inputFrame, inputSeenSequence)) {
    inputSeenSequence = inputFrame.sequence;
    if (!inputTexture || inputWidth != inputFrame.width || inputHeight != inputFrame.height) {
      inputView.Reset();
      inputTexture.Reset();
      D3D11_TEXTURE2D_DESC desc{};
      desc.Width = static_cast<UINT>(inputFrame.width);
      desc.Height = static_cast<UINT>(inputFrame.height);
      desc.MipLevels = 1;
      desc.ArraySize = 1;
      desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
      desc.SampleDesc.Count = 1;
      desc.Usage = D3D11_USAGE_DEFAULT;
      desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
      if (FAILED(gpu.device()->CreateTexture2D(&desc, nullptr, &inputTexture)) ||
          FAILED(gpu.device()->CreateShaderResourceView(inputTexture.Get(), nullptr, &inputView))) {
        inputView.Reset();
        inputTexture.Reset();
        return nullptr;
      }
      inputWidth = inputFrame.width;
      inputHeight = inputFrame.height;
    }
    gpu.context()->UpdateSubresource(inputTexture.Get(), 0, nullptr, inputFrame.bgra.data(), static_cast<UINT>(inputFrame.width) * 4, 0);
  }
  return inputView && current->status().signal ? inputView.Get() : nullptr;
}

void FrameLoop::Impl::publishOutputs() {
  std::vector<OutputInfo> infos;
  lastLost.assign(active.size(), 0);
  for (std::size_t i = 0; i < active.size(); i++) {
    const bool lost = active[i]->lost();
    lastLost[i] = lost ? 1 : 0;
    infos.push_back(describe(*active[i], lost));
  }
  if (active.empty()) infos.push_back(describe(fallback, false));
  const std::lock_guard lock(snapshotMutex);
  outputInfos = std::move(infos);
}

void FrameLoop::Impl::publishIfChanged() {
  // Comparações sem alocar; só se constrói o retrato novo quando alguma coisa mudou.
  bool layersChanged = false;
  const auto slots = stack.slots();
  for (std::size_t i = 0; i < slots.size(); i++) {
    if (lastSeen[i].first != slots[i].state || lastSeen[i].second != slots[i].revision) {
      lastSeen[i] = {slots[i].state, slots[i].revision};
      layersChanged = true;
    }
  }
  bool outputsNeedPublishing = outputsChanged;
  for (std::size_t i = 0; !outputsNeedPublishing && i < active.size(); i++)
    if ((lastLost[i] != 0) != active[i]->lost()) outputsNeedPublishing = true;

  if (layersChanged || journal.empty()) {
    std::vector<LayerInfo> infos = layerInfos(slots);
    std::string text = journalJson(slots);
    const std::lock_guard lock(snapshotMutex);
    layers = std::move(infos);
    journal = std::move(text);
    layersChanged = true;
    snapshotReady = true;
    firstSnapshot.notify_all();
  }
  if (outputsNeedPublishing) {
    for (std::size_t i = 0; i < active.size(); i++)
      if (active[i]->lost() && (i >= lastLost.size() || lastLost[i] == 0)) {
        logLine("saída perdida: " + active[i]->name());
        active[i]->afterLoss();  // uma placa SDI deixa de pôr o último frame no ar
      }
    publishOutputs();
    outputsChanged = false;
  }
  if (layersChanged || outputsNeedPublishing) stateVersion++;
}

void FrameLoop::Impl::run() {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
  // As placas SDI falam por COM e este fio apresenta-lhes os frames.
  const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  auto windowStart = Clock::now();
  int windowFrames = 0;
  bool firstFrame = true;

  while (running) {
    swapOutputs();

    const auto frameStart = Clock::now();
    queue.drainInto(scratch);
    for (Command& command : scratch) {
      if (command.type == Command::Type::Preview) {
        if (command.scene) cue.restore(1, std::move(command.scene), std::move(command.fields), std::move(command.resources));
        else cue.clear(1);
        cueDirty = true;
      } else if (command.type == Command::Type::Editor) {
        // O palco fica parado no segmento e no instante pedidos; sem cena, vazio.
        stage = LayerSlot{};
        if (command.scene) {
          stage.layer = 1;
          stage.state = command.layer == 0 ? LayerState::In : command.layer == 2 ? LayerState::Out : LayerState::Hold;
          stage.t = command.t;
          stage.scene = std::move(command.scene);
          stage.fields = std::move(command.fields);
          stage.resources = std::move(command.resources);
        }
        stageDirty = true;
      } else {
        apply(stack, std::move(command));
      }
    }
    scratch.clear();
    // O que foi pedido antes de arrancar (o que estava no ar) fica logo no estado, sem esperar pelo fim do
    // primeiro frame: é com este retrato que o motor começa a responder à API.
    if (firstFrame) publishIfChanged();
    renderer.render(stack.slots());
    if (cueDirty) {  // a antevisão está parada: só se desenha quando muda
      cueRenderer.render(cue.slots());
      cueDirty = false;
      cueToFeed = true;
    }
    if (stageDirty) {
      stageRenderer.render(std::span<const LayerSlot>(&stage, 1));
      stageDirty = false;
      stageToFeed = true;
    }
    gpu.context()->Flush();
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - frameStart).count();
    renderMs = firstFrame ? ms : renderMs * 0.9 + ms * 0.1;
    firstFrame = false;

    servePreview();
    serveMonitors();

    // As saídas que não marcam o ritmo primeiro (não esperam); a que marca por último (espera pelo seu relógio).
    IOutput* master = pickMaster();
    ID3D11ShaderResourceView* composite = renderer.compositor().result();
    for (const auto& output : active)
      if (output.get() != master && !output->lost()) output->present(composite, false);
    master->present(composite, true);

    delivered++;
    const std::uint64_t masterDropped = master->stats().dropped;
    if (master == lastMaster && masterDropped > lastMasterDropped) dropped += masterDropped - lastMasterDropped;
    lastMaster = master;
    lastMasterDropped = masterDropped;

    if (gpu.removed()) {
      logLine("a placa gráfica perdeu-se; o motor vai fechar para ser relançado");
      deviceLost = true;
      break;
    }

    stack.advance(master->rate().frameDuration());
    publishIfChanged();
    if (++sinceStats >= kStatsEvery) {
      sinceStats = 0;
      refreshOutputStats();
    }

    if (++windowFrames >= 10) {
      const auto now = Clock::now();
      fps = windowFrames / std::chrono::duration<double>(now - windowStart).count();
      windowStart = now;
      windowFrames = 0;
    }
  }

  {
    const std::lock_guard lock(previewMutex);
    previewDone.notify_all();
  }
  {
    const std::lock_guard lock(outputsMutex);
    outputsSwapped.notify_all();
  }
  if (SUCCEEDED(com)) CoUninitialize();
}

FrameLoop::FrameLoop(GpuDevice& gpu, int width, int height) : impl_(std::make_unique<Impl>(gpu, width, height)) {}

FrameLoop::~FrameLoop() { stop(); }

void FrameLoop::setOutputs(std::vector<std::unique_ptr<IOutput>> outputs) { setOutputs(std::move(outputs), nullptr); }

void FrameLoop::setOutputs(std::vector<std::unique_ptr<IOutput>> added, std::function<bool(const IOutput&)> keep) {
  std::vector<std::unique_ptr<IOutput>> old;
  {
    std::unique_lock lock(impl_->outputsMutex);
    impl_->pending = std::move(added);
    impl_->pendingKeep = std::move(keep);
    if (!impl_->running) {
      impl_->mergeOutputs();
      impl_->publishOutputs();
      impl_->stateVersion++;
    } else {
      impl_->hasPending = true;
      impl_->outputsSwapped.wait_for(lock, std::chrono::seconds(2), [&] { return !impl_->hasPending || !impl_->running; });
    }
    old = std::move(impl_->retired);
    impl_->retired.clear();
  }
  old.clear();  // fecha as saídas que saíram, fora do fio de render
}

void FrameLoop::setInput(std::unique_ptr<ISdiInput> input) {
  std::shared_ptr<ISdiInput> old;
  {
    const std::lock_guard lock(impl_->inputMutex);
    old = std::move(impl_->input);
    impl_->input = std::move(input);
    impl_->inputGeneration++;
  }
  old.reset();  // fecha a entrada que saiu (se o fio de render não a tiver ainda na mão)
}

FrameLoop::InputInfo FrameLoop::inputInfo() const {
  std::shared_ptr<ISdiInput> current;
  {
    const std::lock_guard lock(impl_->inputMutex);
    current = impl_->input;
  }
  InputInfo info;
  if (!current) return info;
  info.open = true;
  info.name = current->name();
  info.status = current->status();
  return info;
}

void FrameLoop::setOutputProblems(std::vector<std::string> problems) {
  {
    const std::lock_guard lock(impl_->snapshotMutex);
    impl_->outputProblems = std::move(problems);
  }
  impl_->stateVersion++;
}

bool FrameLoop::submit(Command c) { return impl_->queue.push(std::move(c)); }

void FrameLoop::start() {
  if (impl_->thread.joinable()) return;
  impl_->running = true;
  impl_->thread = std::thread([this] { impl_->run(); });
  // Só volta com o primeiro retrato publicado: quem perguntar pelo estado a seguir já vê o que foi reposto.
  std::unique_lock lock(impl_->snapshotMutex);
  impl_->firstSnapshot.wait_for(lock, std::chrono::seconds(2), [&] { return impl_->snapshotReady; });
}

void FrameLoop::stop() {
  impl_->running = false;
  if (impl_->thread.joinable()) impl_->thread.join();
}

EngineStatus FrameLoop::status() const {
  EngineStatus status;
  status.version = SMARTCG_VERSION;
  status.width = impl_->width;
  status.height = impl_->height;
  status.maxLayers = kLayers;
  status.fps = impl_->fps;
  status.renderMs = impl_->renderMs;
  status.framesDelivered = impl_->delivered;
  status.framesDropped = impl_->dropped;
  status.adapter = narrow(impl_->gpu.adapterName());
  status.monitorsName = impl_->feed.name();
  status.monitorsWidth = impl_->feed.width();
  status.monitorsHeight = impl_->feed.height();
  const std::lock_guard lock(impl_->snapshotMutex);
  status.layers = impl_->layers;
  status.outputs = impl_->outputInfos;
  status.outputProblems = impl_->outputProblems;
  return status;
}

std::string FrameLoop::journal() const {
  const std::lock_guard lock(impl_->snapshotMutex);
  return impl_->journal;
}

std::uint64_t FrameLoop::stateVersion() const { return impl_->stateVersion; }

bool FrameLoop::deviceLost() const { return impl_->deviceLost; }

std::uint64_t FrameLoop::framesDelivered() const { return impl_->delivered; }

std::vector<std::uint8_t> FrameLoop::programPng(int width) { return png(0, width); }

std::vector<std::uint8_t> FrameLoop::previewPng(int width) { return png(1, width); }

std::vector<std::uint8_t> FrameLoop::editorPng(int width) { return png(2, width); }

std::vector<std::uint8_t> FrameLoop::png(int source, int width) {
  int w = 0, h = 0;
  const std::vector<std::uint8_t> pixels = grab(source, width, w, h);
  return encodePng(pixels, w, h);
}

std::vector<std::uint8_t> FrameLoop::scopePng(ScopeMode mode, int width) {
  int w = 0, h = 0;
  const std::vector<std::uint8_t> pixels = grab(3, 480, w, h);  // o programa a 480 de largura chega para as formas de onda
  if (pixels.empty()) return {};
  const int outWidth = std::clamp(width, 120, 1920);
  const int outHeight = mode == ScopeMode::Vector ? outWidth : std::max(60, outWidth * 9 / 16);
  return encodePng(renderScope(pixels.data(), w, h, mode, outWidth, outHeight), outWidth, outHeight);
}

// Pede ao fio de render o frame de uma origem, já em BGRA e ao tamanho pedido; vazio se falhar.
std::vector<std::uint8_t> FrameLoop::grab(int source, int width, int& w, int& h) {
  Impl& s = *impl_;
  w = std::clamp(width, 64, s.width);
  h = std::max(1, static_cast<int>(std::lround(static_cast<double>(w) * s.height / s.width)));

  const std::lock_guard callers(s.previewCallers);
  std::vector<std::uint8_t> pixels;
  {
    std::unique_lock lock(s.previewMutex);
    if (!s.running) return {};
    s.previewWidth = w;
    s.previewHeight = h;
    s.previewSource = source;
    s.preview = Impl::Preview::Requested;
    const bool done = s.previewDone.wait_for(lock, std::chrono::seconds(1), [&] { return s.preview == Impl::Preview::Ready || !s.running; });
    if (done && s.preview == Impl::Preview::Ready) pixels = s.previewPixels;
    s.preview = Impl::Preview::Idle;
  }
  return pixels;
}

}  // namespace smartcg
