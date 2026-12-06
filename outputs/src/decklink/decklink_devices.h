#pragma once

#include <smartcg/core/video_format.h>
#include <smartcg/outputs/sdi.h>

#include "decklink_api.h"

namespace smartcg {

// As placas com saída e keyer que o controlador mostra, numeradas a partir de 1 pela ordem em que ele as dá.
// Não muda nada nas placas (não ativa perfis).
SdiDevices listDeckLinkDevices(const DeckLinkSource& source);

// A placa pedida: primeiro pelo identificador persistente (se não for 0 e existir), senão pelo número.
// `foundIndex` recebe o número da placa encontrada. nullptr se não houver.
Microsoft::WRL::ComPtr<IDeckLink> findDeckLinkDevice(const DeckLinkSource& source, int index, std::int64_t persistentId, int* foundIndex);

// O modo da placa que corresponde a um formato da nossa tabela; bmdModeUnknown se não houver.
BMDDisplayMode displayModeOf(const VideoFormat& format);

// O que os perfis da placa permitem em keyer: no perfil ativo, e em algum perfil.
struct DeckLinkKeying {
  bool externalNow = false, internalNow = false;  // no perfil ativo
  bool external = false, internal = false;        // em algum perfil
};
DeckLinkKeying keyingOf(IDeckLink* device);

}  // namespace smartcg
