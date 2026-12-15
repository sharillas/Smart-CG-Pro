#include <smartcg/outputs/display_output.h>

#include <dxgi1_2.h>
#include <dxgi.h>
#include <smartcg/render/strings.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <future>
#include <mutex>
#include <thread>

#include "clock.h"

namespace smartcg {
namespace {

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

constexpr wchar_t kWindowClass[] = L"SmartCGProOutput";
constexpr int kPreviewWidth = 960, kPreviewHeight = 540;

const wchar_t* contentTitle(OutputContent content) {
  switch (content) {
    case OutputContent::Fill:
      return L"Fill";
    case OutputContent::FillStraight:
      return L"Fill straight";
    case OutputContent::Key:
      return L"Key";
    case OutputContent::Preview:
      return L"Antevisão";
    case OutputContent::FillKey:
      return L"Fill com alfa";
    case OutputContent::FillKeyStraight:
      return L"Fill straight com alfa";
  }
  return L"";
}

// O ecrã ainda existe, no mesmo sítio e com o mesmo tamanho?
bool displayUnchanged(const DisplayInfo& display) {
  for (const DisplayInfo& current : listDisplays())
    if (current.name == display.name)
      return current.x == display.x && current.y == display.y && current.width == display.width && current.height == display.height;
  return false;
}

}  // namespace

struct DisplayOutput::Impl {
  Impl(GpuDevice& g, const DisplayInfo& d, OutputContent c, OutputColor k) : gpu(g), display(d), content(c), color(k), pass(g) {}

  GpuDevice& gpu;
  const DisplayInfo display;
  const OutputContent content;
  const OutputColor color;
  OutputPass pass;

  std::thread thread;                 // a janela e a sua fila de mensagens
  std::atomic<HWND> hwnd{nullptr};
  std::atomic<bool> alive{false};     // a janela existe
  std::atomic<bool> lost{false};
  std::atomic<std::uint64_t> delivered{0}, dropped{0}, timerPaced{0};

  ComPtr<IDXGISwapChain1> swapChain;
  ComPtr<ID3D11RenderTargetView> target;
  int bufferWidth = 0, bufferHeight = 0;
  Clock::time_point lastPresent{};
  bool hasLastPresent = false;

  static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
  void runWindow(std::promise<bool> ready);
  bool createSwapChain();
  bool createTarget();
  void lose();
};

LRESULT CALLBACK DisplayOutput::Impl::windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  if (message == WM_NCCREATE) {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }
  auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  switch (message) {
    case WM_SETCURSOR:
      if (self && !self->display.primary && LOWORD(lParam) == HTCLIENT) {
        SetCursor(nullptr);  // sem cursor por cima do sinal
        return TRUE;
      }
      break;
    case WM_ERASEBKGND:
      return 1;
    case WM_DISPLAYCHANGE:
      // O ecrã de saída desapareceu ou mudou: fecha, para a janela não ir tapar outro ecrã.
      if (self && !self->display.primary && !displayUnchanged(self->display)) DestroyWindow(hwnd);
      return 0;
    case WM_DESTROY:
      if (self) {
        self->alive = false;
        self->hwnd = nullptr;
      }
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

void DisplayOutput::Impl::runWindow(std::promise<bool> ready) {
  SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  const HINSTANCE instance = GetModuleHandleW(nullptr);
  static std::once_flag registered;
  std::call_once(registered, [&] {
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = windowProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    cls.lpszClassName = kWindowClass;
    RegisterClassExW(&cls);
  });

  const std::wstring title = std::wstring(L"Smart CG Pro · ") + contentTitle(content) + L" · ecrã " + std::to_wstring(display.index);
  HWND window = nullptr;
  if (display.primary) {
    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rect{0, 0, kPreviewWidth, kPreviewHeight};
    AdjustWindowRectEx(&rect, style, FALSE, 0);
    window = CreateWindowExW(0, kWindowClass, title.c_str(), style, display.x + 80, display.y + 80, rect.right - rect.left,
                             rect.bottom - rect.top, nullptr, nullptr, instance, this);
  } else {
    window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kWindowClass, title.c_str(), WS_POPUP, display.x,
                             display.y, display.width, display.height, nullptr, nullptr, instance, this);
  }
  if (!window) {
    ready.set_value(false);
    return;
  }
  hwnd = window;
  alive = true;
  ShowWindow(window, SW_SHOWNOACTIVATE);
  ready.set_value(true);

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  alive = false;
}

bool DisplayOutput::Impl::createSwapChain() {
  const HWND window = hwnd;
  RECT client{};
  if (!window || !GetClientRect(window, &client)) return false;
  bufferWidth = std::max<int>(client.right - client.left, 1);
  bufferHeight = std::max<int>(client.bottom - client.top, 1);

  ComPtr<ID3D11Device> device(gpu.device());
  ComPtr<IDXGIDevice> dxgiDevice;
  ComPtr<IDXGIAdapter> adapter;
  ComPtr<IDXGIFactory2> factory;
  if (FAILED(device.As(&dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(&adapter)) || FAILED(adapter->GetParent(IID_PPV_ARGS(&factory))))
    return false;

  DXGI_SWAP_CHAIN_DESC1 desc{};
  desc.Width = static_cast<UINT>(bufferWidth);
  desc.Height = static_cast<UINT>(bufferHeight);
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.BufferCount = 2;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  desc.Scaling = DXGI_SCALING_STRETCH;
  desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
  if (FAILED(factory->CreateSwapChainForHwnd(device.Get(), window, &desc, nullptr, nullptr, &swapChain))) return false;
  // Um frame em fila, no máximo: Present espera pelo ecrã logo a partir do segundo frame, e o atraso é mínimo.
  ComPtr<IDXGIDevice1> latency;
  if (SUCCEEDED(device.As(&latency))) latency->SetMaximumFrameLatency(1);
  factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
  return createTarget();
}

bool DisplayOutput::Impl::createTarget() {
  ComPtr<ID3D11Texture2D> backBuffer;
  return SUCCEEDED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))) &&
         SUCCEEDED(gpu.device()->CreateRenderTargetView(backBuffer.Get(), nullptr, &target));
}

void DisplayOutput::Impl::lose() {
  lost = true;
  if (const HWND window = hwnd) PostMessageW(window, WM_CLOSE, 0, 0);  // não deixar uma janela parada no ecrã
}

DisplayOutput::DisplayOutput(GpuDevice& gpu, const DisplayInfo& display, OutputContent content, OutputColor color)
    : impl_(std::make_unique<Impl>(gpu, display, content, color)) {}

DisplayOutput::~DisplayOutput() { stop(); }

std::string DisplayOutput::name() const {
  return "Ecrã " + std::to_string(impl_->display.index) + " (" + std::to_string(impl_->display.width) + "×" +
         std::to_string(impl_->display.height) + ")";
}

OutputContent DisplayOutput::content() const { return impl_->content; }
OutputColor DisplayOutput::color() const { return impl_->color; }
FrameRate DisplayOutput::rate() const { return rateForRefresh(impl_->display.refreshHz); }
bool DisplayOutput::lost() const { return impl_->lost; }
OutputStats DisplayOutput::stats() const { return {impl_->delivered, impl_->dropped, 0, Reference::NotApplicable}; }
HWND DisplayOutput::window() const { return impl_->hwnd; }
int DisplayOutput::displayIndex() const { return impl_->display.index; }
std::uint64_t DisplayOutput::timerPacedFrames() const { return impl_->timerPaced; }

bool DisplayOutput::start() {
  if (impl_->thread.joinable()) return !impl_->lost;
  std::promise<bool> ready;
  std::future<bool> created = ready.get_future();
  impl_->thread = std::thread([this, promise = std::move(ready)]() mutable { impl_->runWindow(std::move(promise)); });
  if (!created.get() || !impl_->createSwapChain()) {
    impl_->lose();
    return false;
  }
  return true;
}

void DisplayOutput::stop() {
  if (const HWND window = impl_->hwnd) PostMessageW(window, WM_CLOSE, 0, 0);
  if (impl_->thread.joinable()) impl_->thread.join();
  impl_->target.Reset();
  impl_->swapChain.Reset();
}

bool DisplayOutput::present(ID3D11ShaderResourceView* composite, bool waitForClock) {
  Impl& s = *impl_;
  if (s.lost) return false;
  const HWND window = s.hwnd;
  if (!s.alive || !window || !s.swapChain) {
    s.lose();
    return false;
  }

  const double period = rate().frameDuration();
  const auto periodTicks = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(period));

  RECT client{};
  GetClientRect(window, &client);
  const int width = client.right - client.left, height = client.bottom - client.top;
  bool unseen = true;  // sem área visível, o ecrã não marca o passo
  if (width > 0 && height > 0) {
    if (width != s.bufferWidth || height != s.bufferHeight) {
      // A janela mudou de tamanho: refaz os buffers.
      s.target.Reset();
      s.gpu.context()->OMSetRenderTargets(0, nullptr, nullptr);
      if (FAILED(s.swapChain->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, 0)) ||
          !s.createTarget()) {
        s.lose();
        return false;
      }
      s.bufferWidth = width;
      s.bufferHeight = height;
    }
    s.pass.render(composite, s.target.Get(), width, height, s.content, s.color);
    const HRESULT presented = s.swapChain->Present(waitForClock ? 1 : 0, 0);
    if (FAILED(presented)) {  // gráfica removida ou driver reiniciado
      s.lose();
      return false;
    }
    unseen = presented == DXGI_STATUS_OCCLUDED;
  }
  s.delivered++;

  if (waitForClock) {
    auto now = Clock::now();
    if (s.hasLastPresent) {
      // Normalmente é o ecrã que marca o passo (Present espera por ele). Com a janela minimizada ou tapada
      // o Windows não espera: aí, e só aí, marca-se o passo com o relógio do sistema.
      if (unseen || now - s.lastPresent < periodTicks / 4) {
        s.timerPaced++;
        const auto deadline = s.lastPresent + periodTicks;
        sleepUntil(deadline);
        now = Clock::now();
        // O passo conta-se pelo instante marcado, não pela hora a que o fio acordou: o atraso de cada
        // despertar não se acumula e o programa não fica mais lento do que a sua cadência.
        if (now - deadline < periodTicks) now = deadline;
      }
      const double elapsed = std::chrono::duration<double>(now - s.lastPresent).count();
      const auto late = static_cast<long long>(std::floor(elapsed / period + 0.5)) - 1;
      if (late > 0) s.dropped += static_cast<std::uint64_t>(late);
    }
    s.lastPresent = now;
    s.hasLastPresent = true;
  }
  return true;
}

}  // namespace smartcg
