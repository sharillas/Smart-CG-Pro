#include "clock.h"

#include <windows.h>

#include <timeapi.h>

namespace smartcg {
namespace {

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

// Um temporizador de alta resolução por fio (Windows 10 1803 ou mais recente); nullptr se não houver.
HANDLE threadTimer() {
  struct Holder {
    HANDLE handle = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    ~Holder() {
      if (handle) CloseHandle(handle);
    }
  };
  thread_local Holder holder;
  return holder.handle;
}

}  // namespace

void sleepUntil(std::chrono::steady_clock::time_point when) {
  using namespace std::chrono;
  const auto remaining = when - steady_clock::now();
  if (remaining <= steady_clock::duration::zero()) return;

  if (const HANDLE timer = threadTimer()) {
    LARGE_INTEGER due;
    due.QuadPart = -duration_cast<duration<long long, std::ratio<1, 10000000>>>(remaining).count();  // relativo, em unidades de 100 ns
    if (due.QuadPart < 0 && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
      WaitForSingleObject(timer, INFINITE);
      return;
    }
  }
  // Sem temporizador de alta resolução: relógio do sistema a 1 ms.
  timeBeginPeriod(1);
  Sleep(static_cast<DWORD>(duration_cast<milliseconds>(remaining).count()));
  timeEndPeriod(1);
  while (steady_clock::now() < when) SwitchToThread();
}

}  // namespace smartcg
