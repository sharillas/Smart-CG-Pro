#include "decklink_devices.h"

#include <utility>
#include <vector>

namespace smartcg {
namespace {

using Microsoft::WRL::ComPtr;

bool flag(IDeckLinkProfileAttributes* attributes, BMDDeckLinkAttributeID id) {
  BOOL value = FALSE;
  return attributes && SUCCEEDED(attributes->GetFlag(id, &value)) && value;
}

// Neste perfil o sub-dispositivo existe como saída? (Numa placa em pares, o segundo conector de cada par fica inativo.)
bool activeIn(IDeckLinkProfileAttributes* attributes) {
  LONGLONG duplex = 0;
  if (!attributes || FAILED(attributes->GetInt(BMDDeckLinkDuplex, &duplex))) return true;  // a placa não o diz: conta como ativo
  return duplex != bmdDuplexInactive;
}

// As placas que servem (saída + keyer), pela ordem do controlador. false se não houver controlador.
bool usableDevices(const DeckLinkSource& source, std::vector<ComPtr<IDeckLink>>& devices) {
  ComPtr<IDeckLinkIterator> iterator;
  if (!source.createIterator || FAILED(source.createIterator(&iterator)) || !iterator) return false;
  ComPtr<IDeckLink> device;
  while (iterator->Next(&device) == S_OK && device) {
    ComPtr<IDeckLinkOutput> output;
    ComPtr<IDeckLinkKeyer> keyer;
    if (FAILED(device.As(&output)) || FAILED(device.As(&keyer))) continue;
    const DeckLinkKeying keying = keyingOf(device.Get());
    if (!keying.external && !keying.internal) continue;
    devices.push_back(device);
  }
  return true;
}

std::int64_t persistentIdOf(IDeckLink* device) {
  ComPtr<IDeckLinkProfileAttributes> attributes;
  LONGLONG id = 0;
  if (FAILED(device->QueryInterface(IID_PPV_ARGS(&attributes))) || FAILED(attributes->GetInt(BMDDeckLinkPersistentID, &id))) return 0;
  return id;
}

}  // namespace

DeckLinkKeying keyingOf(IDeckLink* device) {
  DeckLinkKeying keying;
  if (!device) return keying;
  ComPtr<IDeckLinkProfileAttributes> active;
  if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&active))) && activeIn(active.Get())) {
    keying.externalNow = flag(active.Get(), BMDDeckLinkSupportsExternalKeying);
    keying.internalNow = flag(active.Get(), BMDDeckLinkSupportsInternalKeying);
  }
  keying.external = keying.externalNow;
  keying.internal = keying.internalNow;

  // Uma placa com vários perfis (Duo 2, Quad 2, 8K Pro) só tem keyer nos perfis em que os conectores andam aos pares.
  ComPtr<IDeckLinkProfileManager> manager;
  ComPtr<IDeckLinkProfileIterator> profiles;
  if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&manager))) && manager && SUCCEEDED(manager->GetProfiles(&profiles)) && profiles) {
    ComPtr<IDeckLinkProfile> profile;
    while (profiles->Next(&profile) == S_OK && profile) {
      ComPtr<IDeckLinkProfileAttributes> attributes;
      if (FAILED(profile.As(&attributes)) || !activeIn(attributes.Get())) continue;
      keying.external = keying.external || flag(attributes.Get(), BMDDeckLinkSupportsExternalKeying);
      keying.internal = keying.internal || flag(attributes.Get(), BMDDeckLinkSupportsInternalKeying);
    }
  }
  return keying;
}

BMDDisplayMode displayModeOf(const VideoFormat& format) {
  static const std::pair<std::string_view, BMDDisplayMode> kModes[] = {
      {"1080p50", bmdModeHD1080p50},   {"1080p5994", bmdModeHD1080p5994}, {"1080p60", bmdModeHD1080p6000}, {"1080p25", bmdModeHD1080p25},
      {"1080p2997", bmdModeHD1080p2997}, {"1080p30", bmdModeHD1080p30},   {"1080i50", bmdModeHD1080i50},   {"1080i5994", bmdModeHD1080i5994},
      {"2160p50", bmdMode4K2160p50},   {"2160p5994", bmdMode4K2160p5994}, {"2160p60", bmdMode4K2160p60}, {"2160p25", bmdMode4K2160p25},
      {"2160p2997", bmdMode4K2160p2997}, {"2160p30", bmdMode4K2160p30},
      {"720p50", bmdModeHD720p50},     {"720p5994", bmdModeHD720p5994},   {"720p60", bmdModeHD720p60},
  };
  for (const auto& [id, mode] : kModes)
    if (id == format.id) return mode;
  return bmdModeUnknown;
}

SdiDevices listDeckLinkDevices(const DeckLinkSource& source) {
  SdiDevices found;
  std::vector<ComPtr<IDeckLink>> devices;
  if (!usableDevices(source, devices)) {
    found.availability = SdiAvailability::DriverMissing;
    return found;
  }
  found.availability = SdiAvailability::Ok;

  int index = 0;
  for (const ComPtr<IDeckLink>& device : devices) {
    SdiDeviceInfo info;
    info.index = ++index;
    BSTR text = nullptr;
    if (SUCCEEDED(device->GetDisplayName(&text))) info.name = takeBstr(text);
    text = nullptr;
    if (SUCCEEDED(device->GetModelName(&text))) info.model = takeBstr(text);
    if (info.name.empty()) info.name = info.model.empty() ? "DeckLink " + std::to_string(info.index) : info.model;
    info.persistentId = persistentIdOf(device.Get());

    const DeckLinkKeying keying = keyingOf(device.Get());
    info.externalKey = keying.external;
    info.internalKey = keying.internal;
    ComPtr<IDeckLinkProfileAttributes> attributes;
    if (SUCCEEDED(device.As(&attributes))) info.referenceInput = flag(attributes.Get(), BMDDeckLinkHasReferenceInput);

    ComPtr<IDeckLinkOutput> output;
    if (SUCCEEDED(device.As(&output))) {
      const auto flags = static_cast<BMDSupportedVideoModeFlags>(bmdSupportedVideoModeKeying | bmdSupportedVideoModeInAnyProfile);
      for (const VideoFormat& format : videoFormats()) {
        BMDDisplayMode actual = bmdModeUnknown;
        BOOL supported = FALSE;
        if (SUCCEEDED(output->DoesSupportVideoMode(bmdVideoConnectionUnspecified, displayModeOf(format), bmdFormat8BitBGRA,
                                                   bmdNoVideoOutputConversion, flags, &actual, &supported)) &&
            supported)
          info.formats.emplace_back(format.id);
      }
    }
    found.devices.push_back(std::move(info));
  }
  return found;
}

ComPtr<IDeckLink> findDeckLinkDevice(const DeckLinkSource& source, int index, std::int64_t persistentId, int* foundIndex) {
  std::vector<ComPtr<IDeckLink>> devices;
  if (!usableDevices(source, devices)) return nullptr;
  if (persistentId != 0) {
    for (std::size_t i = 0; i < devices.size(); i++)
      if (persistentIdOf(devices[i].Get()) == persistentId) {
        if (foundIndex) *foundIndex = static_cast<int>(i) + 1;
        return devices[i];
      }
    return nullptr;  // a placa pedida já não está: não se usa outra que tenha ficado com o número dela
  }
  if (index < 1 || static_cast<std::size_t>(index) > devices.size()) return nullptr;
  if (foundIndex) *foundIndex = index;
  return devices[static_cast<std::size_t>(index - 1)];
}

}  // namespace smartcg
