#include <smartcg/outputs/sdi.h>

#include <smartcg/render/strings.h>

#include "decklink_api.h"

namespace smartcg {

using Microsoft::WRL::ComPtr;

DeckLinkSource systemDeckLink() {
  return {[](IDeckLinkIterator** iterator) {
    return CoCreateInstance(CLSID_CDeckLinkIterator, nullptr, CLSCTX_ALL, IID_IDeckLinkIterator, reinterpret_cast<void**>(iterator));
  }};
}

std::string takeBstr(BSTR text) {
  if (!text) return {};
  std::string utf8 = narrow(std::wstring(text, SysStringLen(text)));
  SysFreeString(text);
  return utf8;
}

SdiDevices listSdiDevices() {
  const DeckLinkComScope com;
  ComPtr<IDeckLinkIterator> iterator;
  if (FAILED(systemDeckLink().createIterator(&iterator)) || !iterator) return {SdiAvailability::DriverMissing, {}};
  return {SdiAvailability::Ok, {}};
}

std::unique_ptr<IOutput> openSdiOutput(GpuDevice&, const SdiSpec& spec, std::string& problem) {
  if (listSdiDevices().availability == SdiAvailability::DriverMissing) {
    problem = "o controlador Desktop Video da Blackmagic não está instalado";
    return nullptr;
  }
  problem = "a placa SDI " + std::to_string(spec.device) + " não existe";
  return nullptr;
}

}  // namespace smartcg
