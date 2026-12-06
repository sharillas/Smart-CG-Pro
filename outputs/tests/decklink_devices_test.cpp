#include <doctest/doctest.h>

#include "decklink/decklink_devices.h"
#include "fake_decklink.h"

using namespace smartcg;
using namespace smartcg::testing;

TEST_CASE("lista só placas com saída e keyer, numeradas pela ordem do controlador") {
  FakeDeckLink a, captureOnly, noKeyer, b;
  captureOnly.options.hasOutput = false;
  noKeyer.options.hasKeyer = false;
  b.options.name = L"DeckLink Duo 2 (2)"; b.options.persistentId = 1002;
  const SdiDevices found = listDeckLinkDevices(fakeSource({&a, &captureOnly, &noKeyer, &b}));
  CHECK(found.availability == SdiAvailability::Ok);
  REQUIRE(found.devices.size() == 2);
  CHECK(found.devices[0].index == 1); CHECK(found.devices[1].index == 2);
  CHECK(found.devices[0].name == "DeckLink Duo 2 (1)"); CHECK(found.devices[1].name == "DeckLink Duo 2 (2)");
  CHECK(found.devices[0].model == "DeckLink Duo 2");
  CHECK(found.devices[0].persistentId == 1001); CHECK(found.devices[1].persistentId == 1002);
  CHECK(found.devices[0].externalKey); CHECK(found.devices[0].internalKey); CHECK(found.devices[0].referenceInput);
}

TEST_CASE("os formatos são os da nossa tabela que a placa aceita com keyer, pela ordem da tabela") {
  FakeDeckLink a;
  const SdiDevices found = listDeckLinkDevices(fakeSource({&a}));
  REQUIRE(found.devices.size() == 1);
  CHECK(found.devices[0].formats == std::vector<std::string>{"1080p50", "1080i50", "720p50"});
}

TEST_CASE("uma placa cujo perfil ativo não tem keyer mas outro tem aparece com keyer e com os formatos") {
  FakeDeckLink a; a.options.keyerNeedsProfile = true;
  const SdiDevices found = listDeckLinkDevices(fakeSource({&a}));
  REQUIRE(found.devices.size() == 1);
  CHECK(found.devices[0].externalKey); CHECK(found.devices[0].internalKey);
  CHECK(found.devices[0].formats.size() == 3);
  CHECK_FALSE(a.activeProfileHasKeyer());                              // listar não muda o perfil da placa
}

TEST_CASE("só keyer externo, sem referência, sem identificador") {
  FakeDeckLink a; a.options.internalKey = false; a.options.referenceInput = false; a.options.persistentId = 0;
  const SdiDevices found = listDeckLinkDevices(fakeSource({&a}));
  REQUIRE(found.devices.size() == 1);
  CHECK(found.devices[0].externalKey); CHECK_FALSE(found.devices[0].internalKey);
  CHECK_FALSE(found.devices[0].referenceInput); CHECK(found.devices[0].persistentId == 0);
}

TEST_CASE("procurar a placa: o identificador persistente ganha ao índice") {
  FakeDeckLink a, b; b.options.persistentId = 1002;
  const DeckLinkSource source = fakeSource({&a, &b});
  int index = 0;
  CHECK(findDeckLinkDevice(source, 1, 1002, &index).Get() == static_cast<IDeckLink*>(&b)); CHECK(index == 2);
  CHECK(findDeckLinkDevice(source, 2, 0, &index).Get() == static_cast<IDeckLink*>(&b));    CHECK(index == 2);
  CHECK(findDeckLinkDevice(source, 1, 9999, &index) == nullptr);       // a placa gravada já não está: não se usa outra no lugar dela
  CHECK(findDeckLinkDevice(source, 3, 0, &index) == nullptr);
  CHECK(findDeckLinkDevice(source, 0, 0, &index) == nullptr);
}

TEST_CASE("sem controlador: DriverMissing, e nenhuma placa") {
  const DeckLinkSource none{[](IDeckLinkIterator** iterator) {
    *iterator = nullptr;
    return REGDB_E_CLASSNOTREG;
  }};
  const SdiDevices found = listDeckLinkDevices(none);
  CHECK(found.availability == SdiAvailability::DriverMissing); CHECK(found.devices.empty());
  int index = 0;
  CHECK(findDeckLinkDevice(none, 1, 0, &index) == nullptr);
}

TEST_CASE("o modo da placa para cada formato da tabela") {
  CHECK(displayModeOf(*findVideoFormat("1080i50")) == bmdModeHD1080i50);
  CHECK(displayModeOf(*findVideoFormat("1080p5994")) == bmdModeHD1080p5994);
  CHECK(displayModeOf(*findVideoFormat("720p60")) == bmdModeHD720p60);
  for (const VideoFormat& format : videoFormats()) CHECK(displayModeOf(format) != bmdModeUnknown);
}

TEST_CASE("um sub-dispositivo que fica inativo no perfil com keyer não aparece na lista") {
  // Numa Duo 2 em pares, o segundo conector de cada par deixa de ser uma saída: não se pode abrir.
  FakeDeckLink pair, second;
  pair.options.keyerNeedsProfile = true;
  second.options.keyerNeedsProfile = true; second.options.inactiveWithKeyer = true; second.options.name = L"DeckLink Duo 2 (3)";
  const SdiDevices found = listDeckLinkDevices(fakeSource({&pair, &second}));
  REQUIRE(found.devices.size() == 1);
  CHECK(found.devices[0].name == "DeckLink Duo 2 (1)");
  int index = 0;
  CHECK(findDeckLinkDevice(fakeSource({&pair, &second}), 2, 0, &index) == nullptr);
}
