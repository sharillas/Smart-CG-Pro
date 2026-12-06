#pragma once

// As interfaces COM do SDK DeckLink. O cabeçalho é gerado na compilação a partir do DeckLinkAPI.idl do
// SDK (ver cmake/DeckLink.cmake); nem ele nem o SDK fazem parte do repositório.

#include <windows.h>

#include <objbase.h>
#include <wrl/client.h>

#pragma warning(push, 0)
#include <DeckLinkAPI_h.h>
#pragma warning(pop)

#include <functional>
#include <string>

namespace smartcg {

// De onde vêm as placas. A sério é o controlador Desktop Video; nos testes é uma placa simulada.
struct DeckLinkSource {
  std::function<HRESULT(IDeckLinkIterator**)> createIterator;
};

DeckLinkSource systemDeckLink();  // CoCreateInstance(CLSID_CDeckLinkIterator)

// O COM iniciado neste fio enquanto o objeto viver (as placas usam-se de fios sem apartamento próprio).
struct DeckLinkComScope {
  DeckLinkComScope() : hr_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
  ~DeckLinkComScope() {
    if (SUCCEEDED(hr_)) CoUninitialize();
  }
  DeckLinkComScope(const DeckLinkComScope&) = delete;
  DeckLinkComScope& operator=(const DeckLinkComScope&) = delete;

 private:
  HRESULT hr_;
};

// Um texto do SDK (BSTR) em UTF-8; liberta o BSTR.
std::string takeBstr(BSTR text);

}  // namespace smartcg
