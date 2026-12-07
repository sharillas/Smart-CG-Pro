#include <doctest/doctest.h>
#include <smartcg/core/tsl.h>

#include <cstdint>
#include <string>
#include <vector>

using namespace smartcg;

namespace {
std::vector<std::uint8_t> packet(int address, int control, const std::string& text = "CAM 1") {
  std::vector<std::uint8_t> b(18, ' ');
  b[0] = static_cast<std::uint8_t>(0x80 + address);
  b[1] = static_cast<std::uint8_t>(control);
  for (std::size_t i = 0; i < text.size() && i < 16; ++i) b[2 + i] = static_cast<std::uint8_t>(text[i]);
  return b;
}
}  // namespace

TEST_CASE("TSL 3.1: endereço, tallies e texto") {
  const auto d = parseTsl31(packet(3, 0b0000'0101, "Camara 3"));
  REQUIRE(d.displays.size() == 1);
  CHECK(d.displays[0].address == 3);
  CHECK(d.displays[0].tally[0]);
  CHECK_FALSE(d.displays[0].tally[1]);
  CHECK(d.displays[0].tally[2]);
  CHECK_FALSE(d.displays[0].tally[3]);
  CHECK(d.displays[0].text == "Camara 3");  // sem os espaços do fim
  CHECK(d.rejected == 0);
}

TEST_CASE("TSL 3.1: vários ecrãs no mesmo datagrama") {
  auto a = packet(1, 1); const auto b = packet(2, 2);
  a.insert(a.end(), b.begin(), b.end());
  const auto d = parseTsl31(a);
  REQUIRE(d.displays.size() == 2);
  CHECK(d.displays[1].address == 2);
  CHECK(d.displays[1].tally[1]);
}

TEST_CASE("TSL 3.1: o que não tem o tamanho ou o endereço certos é recusado") {
  CHECK(parseTsl31({}).displays.empty());
  auto shortPacket = packet(1, 0); shortPacket.pop_back();
  const auto s = parseTsl31(shortPacket);
  CHECK(s.displays.empty());
  CHECK(s.rejected == 1);
  auto noHighBit = packet(1, 0); noHighBit[0] = 0x05;       // o bit 7 do endereço tem de estar ligado
  CHECK(parseTsl31(noHighBit).displays.empty());
  CHECK(parseTsl31(std::vector<std::uint8_t>(18 * 100, 0x81)).displays.size() == kMaxTslDisplays);
}

TEST_CASE("Tally: só as mudanças disparam, e o primeiro 'apagado' não é mudança") {
  TallyTracker t;
  CHECK(t.update(parseTsl31(packet(3, 0))).empty());                      // apagado à primeira: nada
  const auto on = t.update(parseTsl31(packet(3, 1)));                     // acendeu o tally 1
  REQUIRE(on.size() == 1);
  CHECK(on[0].source == 3); CHECK(on[0].lamp == 1); CHECK(on[0].on);
  CHECK(t.update(parseTsl31(packet(3, 1))).empty());                      // repetição: nada
  const auto both = t.update(parseTsl31(packet(3, 0b11)));                // acendeu também o 2
  REQUIRE(both.size() == 1);
  CHECK(both[0].lamp == 2); CHECK(both[0].on);
  const auto off = t.update(parseTsl31(packet(3, 0)));                    // apagaram os dois
  REQUIRE(off.size() == 2);
  CHECK_FALSE(off[0].on); CHECK_FALSE(off[1].on);
}

TEST_CASE("Tally: um ecrã que aparece já aceso dispara") {
  TallyTracker t;
  const auto e = t.update(parseTsl31(packet(7, 0b10)));
  REQUIRE(e.size() == 1);
  CHECK(e[0].source == 7); CHECK(e[0].lamp == 2); CHECK(e[0].on);
}
