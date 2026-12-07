#include <doctest/doctest.h>
#include <smartcg/core/osc.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using namespace smartcg;

namespace {

using Bytes = std::vector<std::uint8_t>;

void pad(Bytes& b) { while (b.size() % 4 != 0) b.push_back(0); }
void putString(Bytes& b, const std::string& s) { b.insert(b.end(), s.begin(), s.end()); b.push_back(0); pad(b); }
void putInt(Bytes& b, std::int32_t v) { for (int shift = 24; shift >= 0; shift -= 8) b.push_back(static_cast<std::uint8_t>((static_cast<std::uint32_t>(v) >> shift) & 0xFF)); }
void putFloat(Bytes& b, float v) { std::uint32_t bits; std::memcpy(&bits, &v, 4); putInt(b, static_cast<std::int32_t>(bits)); }

// Uma mensagem: endereço, etiquetas de tipo e os argumentos já codificados em `args`.
Bytes message(const std::string& address, const std::string& tags, const Bytes& args = {}) {
  Bytes b;
  putString(b, address);
  putString(b, "," + tags);
  b.insert(b.end(), args.begin(), args.end());
  return b;
}

Bytes bundle(const std::vector<Bytes>& elements) {
  Bytes b;
  putString(b, "#bundle");
  for (int i = 0; i < 7; ++i) b.push_back(0);
  b.push_back(1);  // "imediatamente"
  for (const Bytes& e : elements) { putInt(b, static_cast<std::int32_t>(e.size())); b.insert(b.end(), e.begin(), e.end()); }
  return b;
}

}  // namespace

TEST_CASE("OSC: uma mensagem sem argumentos") {
  const OscPacket p = parseOsc(message("/smartcg/take", ""));
  REQUIRE(p.messages.size() == 1);
  CHECK(p.messages[0].address == "/smartcg/take");
  CHECK(p.messages[0].args.empty());
  CHECK(p.rejected == 0);
}

TEST_CASE("OSC: inteiro, real, texto e os três sem dados") {
  Bytes args;
  putInt(args, -7);
  putFloat(args, 0.5f);
  putString(args, "olá");  // UTF-8, com acentos
  const OscPacket p = parseOsc(message("/x", "ifsTFN", args));
  REQUIRE(p.messages.size() == 1);
  const auto& a = p.messages[0].args;
  REQUIRE(a.size() == 6);
  CHECK(a[0].type == OscArg::Type::Int);   CHECK(a[0].intValue == -7);
  CHECK(a[1].type == OscArg::Type::Float); CHECK(a[1].floatValue == doctest::Approx(0.5));
  CHECK(a[2].type == OscArg::Type::String); CHECK(a[2].text == "olá");
  CHECK(a[3].type == OscArg::Type::True);
  CHECK(a[4].type == OscArg::Type::False);
  CHECK(a[5].type == OscArg::Type::Nil);
}

TEST_CASE("OSC: argumentos de tipos que não se usam são saltados com o tamanho certo") {
  Bytes args;
  putInt(args, 0); putInt(args, 0);  // h: 8 bytes
  putInt(args, 3); args.push_back('a'); args.push_back('b'); args.push_back('c'); args.push_back(0);  // b: blob de 3 bytes + 1 de enchimento
  putInt(args, 42);                  // i, depois do blob
  const OscPacket p = parseOsc(message("/x", "hbi", args));
  REQUIRE(p.messages.size() == 1);
  REQUIRE(p.messages[0].args.size() == 3);
  CHECK(p.messages[0].args[0].type == OscArg::Type::Other);
  CHECK(p.messages[0].args[1].type == OscArg::Type::Other);
  CHECK(p.messages[0].args[2].intValue == 42);
}

TEST_CASE("OSC: um bundle leva várias mensagens, e bundles dentro de bundles") {
  const Bytes inner = bundle({message("/c", "")});
  const OscPacket p = parseOsc(bundle({message("/a", ""), message("/b", ""), inner}));
  REQUIRE(p.messages.size() == 3);
  CHECK(p.messages[0].address == "/a");
  CHECK(p.messages[1].address == "/b");
  CHECK(p.messages[2].address == "/c");
  CHECK(p.rejected == 0);
}

TEST_CASE("OSC: uma mensagem sem etiquetas de tipo (OSC antigo) vale como sem argumentos") {
  Bytes b; putString(b, "/velho");
  const OscPacket p = parseOsc(b);
  REQUIRE(p.messages.size() == 1);
  CHECK(p.messages[0].address == "/velho");
  CHECK(p.messages[0].args.empty());
}

TEST_CASE("OSC: lixo, pacotes cortados e mensagens estragadas são recusados sem rebentar") {
  CHECK(parseOsc({}).messages.empty());
  CHECK(parseOsc(Bytes{'h', 'e', 'l', 'l', 'o', 0, 0, 0}).rejected == 1);          // não começa por /
  Bytes cut = message("/x", "i"); // falta o inteiro
  CHECK(parseOsc(cut).messages.empty());
  CHECK(parseOsc(cut).rejected == 1);
  Bytes noNul{'/', 'a', 'b', 'c'};                                                 // texto sem terminador
  CHECK(parseOsc(noNul).messages.empty());
  Bytes badBundle = bundle({message("/a", "")});
  badBundle.resize(badBundle.size() - 2);                                           // elemento cortado
  CHECK(parseOsc(badBundle).messages.empty());
  Bytes hugeElement = bundle({});
  putInt(hugeElement, 1000000);                                                    // tamanho maior do que o pacote
  CHECK(parseOsc(hugeElement).rejected == 1);
  Bytes unknown = message("/x", "Z");                                              // etiqueta que não se conhece
  CHECK(parseOsc(unknown).messages.empty());
  CHECK(parseOsc(unknown).rejected == 1);
}

TEST_CASE("OSC: as mensagens boas de um bundle passam mesmo com uma má pelo meio") {
  const OscPacket p = parseOsc(bundle({message("/a", ""), message("/mal", "i"), message("/c", "")}));
  REQUIRE(p.messages.size() == 2);
  CHECK(p.messages[0].address == "/a");
  CHECK(p.messages[1].address == "/c");
  CHECK(p.rejected == 1);
}

TEST_CASE("OSC: limites (bundles aninhados, mensagens a mais, texto enorme)") {
  Bytes deep = message("/fundo", "");
  for (int i = 0; i < 12; ++i) deep = bundle({deep});  // 12 níveis: acima do limite
  CHECK(parseOsc(deep).messages.empty());
  CHECK(parseOsc(deep).rejected >= 1);

  std::vector<Bytes> many;
  for (int i = 0; i < static_cast<int>(kMaxOscMessages) + 50; ++i) many.push_back(message("/m", ""));
  const OscPacket p = parseOsc(bundle(many));
  CHECK(p.messages.size() == kMaxOscMessages);
  CHECK(p.rejected == 50);

  Bytes args; putString(args, std::string(kMaxOscString + 1, 'x'));
  CHECK(parseOsc(message("/x", "s", args)).messages.empty());
}

TEST_CASE("OSC: o texto de um argumento, seja do tipo que for") {
  OscArg i; i.type = OscArg::Type::Int; i.intValue = 12;
  OscArg f; f.type = OscArg::Type::Float; f.floatValue = 1.5f;
  OscArg s; s.type = OscArg::Type::String; s.text = "abc";
  OscArg t; t.type = OscArg::Type::True;
  CHECK(oscArgText(i) == "12");
  CHECK(oscArgText(f) == "1.5");
  CHECK(oscArgText(s) == "abc");
  CHECK(oscArgText(t) == "true");
}
