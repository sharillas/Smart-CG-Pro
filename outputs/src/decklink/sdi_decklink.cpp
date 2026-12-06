#include <smartcg/outputs/sdi.h>

#include <smartcg/render/strings.h>

#include "decklink_api.h"
#include "decklink_devices.h"
#include "decklink_output.h"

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
  return listDeckLinkDevices(systemDeckLink());
}

std::unique_ptr<IOutput> openSdiOutput(GpuDevice& gpu, const SdiSpec& spec, std::string& problem) {
  const DeckLinkComScope com;
  const VideoFormat* format = findVideoFormat(spec.format);
  if (!format) {
    problem = "o formato \"" + spec.format + "\" não existe";
    return nullptr;
  }
  const DeckLinkSource source = systemDeckLink();
  if (listDeckLinkDevices(source).availability == SdiAvailability::DriverMissing) {
    problem = "o controlador Desktop Video da Blackmagic não está instalado";
    return nullptr;
  }
  int index = 0;
  Microsoft::WRL::ComPtr<IDeckLink> device = findDeckLinkDevice(source, spec.device, spec.persistentId, &index);
  if (!device) {
    problem = spec.persistentId != 0 ? "a placa SDI escolhida (era a " + std::to_string(spec.device) + ") já não está ligada"
                                     : "a placa SDI " + std::to_string(spec.device) + " não existe";
    return nullptr;
  }
  auto output = std::make_unique<DeckLinkOutput>(gpu, std::move(device), index, spec, *format);
  if (!output->start()) {
    problem = "placa SDI " + std::to_string(index) + ": " + output->problem();
    return nullptr;
  }
  return output;
}

}  // namespace smartcg
