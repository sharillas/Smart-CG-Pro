#pragma once

// Ajudas internas para as APIs do Windows.

#include <objbase.h>
#include <windows.h>

#include <cstdio>
#include <stdexcept>
#include <string>

namespace smartcg {

inline std::string hresultText(HRESULT hr) {
  char buffer[16];
  std::snprintf(buffer, sizeof(buffer), "0x%08lX", static_cast<unsigned long>(hr));
  return buffer;
}

// Lança std::runtime_error se a chamada falhou.
inline void check(HRESULT hr, const char* what) {
  if (FAILED(hr)) throw std::runtime_error(std::string(what) + " falhou (" + hresultText(hr) + ")");
}

// Garante o COM iniciado neste fio enquanto o objeto viver.
struct ComScope {
  ComScope() : hr_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
  ~ComScope() {
    if (SUCCEEDED(hr_)) CoUninitialize();
  }
  ComScope(const ComScope&) = delete;
  ComScope& operator=(const ComScope&) = delete;

 private:
  HRESULT hr_;
};

}  // namespace smartcg
