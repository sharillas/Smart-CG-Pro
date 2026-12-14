#include <doctest/doctest.h>

#include <smartcg/core/snappy.h>

#include <string>
#include <vector>

using namespace smartcg;

namespace {
std::string unpack(const std::vector<std::uint8_t>& in) {
  const std::size_t n = snappyLength(in.data(), in.size());
  std::string out(n, '\0');
  snappyUncompress(in.data(), in.size(), reinterpret_cast<std::uint8_t*>(out.data()), n);
  return out;
}
}  // namespace

TEST_CASE("snappy: um texto só com literais") {
  CHECK(unpack({0x03, 0x08, 'a', 'b', 'c'}) == "abc");
  CHECK(unpack({0x00}).empty());
}

TEST_CASE("snappy: cópias, incluindo as que se sobrepõem") {
  // "abc" e depois 6 bytes copiados de 3 atrás: abcabcabc
  CHECK(unpack({0x09, 0x08, 'a', 'b', 'c', 0x09, 0x03}) == "abcabcabc");
  // cópia com deslocamento de 2 bytes: tag 10, tamanho 4 (3<<2|2), deslocamento 4
  CHECK(unpack({0x08, 0x0C, 'w', 'x', 'y', 'z', 0x0E, 0x04, 0x00}) == "wxyzwxyz");
}

TEST_CASE("snappy: literais compridos (tamanho em bytes a seguir ao tag)") {
  std::string text(100, 'q');
  std::vector<std::uint8_t> in{100, 0xF0 /* 60<<2: o tamanho segue num byte */, 99};
  in.insert(in.end(), text.begin(), text.end());
  CHECK(unpack(in) == text);
}

TEST_CASE("snappy: recusa fluxos estragados") {
  const auto fails = [](std::vector<std::uint8_t> in) {
    try {
      unpack(in);
    } catch (const MediaError&) { return true; }
    return false;
  };
  CHECK(fails({0x03, 0x08, 'a', 'b'}));                          // literal truncado
  CHECK(fails({0x04, 0x08, 'a', 'b', 'c'}));                     // diz 4 e só dá 3
  CHECK(fails({0x02, 0x08, 'a', 'b', 'c'}));                     // diz 2 e dá 3
  CHECK(fails({0x06, 0x08, 'a', 'b', 'c', 0x01, 0x05}));         // copia de mais atrás do que o que já escreveu
  CHECK(fails({0x06, 0x08, 'a', 'b', 'c', 0x01, 0x00}));         // deslocamento 0
  CHECK(fails({0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F}));            // tamanho absurdo
  CHECK(fails({}));
}
