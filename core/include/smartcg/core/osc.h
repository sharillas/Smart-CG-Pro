#pragma once

// Descodificador de OSC 1.0 (Open Sound Control) sobre UDP: mensagens e bundles. Só lê; o motor não envia OSC.
// Tudo o que não se percebe é recusado e contado, nunca lança.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace smartcg {

inline constexpr std::size_t kMaxOscPacket = 65507;  // o maior datagrama UDP
inline constexpr std::size_t kMaxOscMessages = 256;  // por pacote
inline constexpr std::size_t kMaxOscArgs = 16;       // por mensagem
inline constexpr std::size_t kMaxOscString = 1024;   // bytes de um endereço ou de um texto
inline constexpr int kMaxOscDepth = 8;               // bundles dentro de bundles

struct OscArg {
  // Other: um argumento de um tipo que o Smart CG Pro não usa (blob, 64 bits, cor…); fica no lugar para os índices baterem certo.
  enum class Type { Int, Float, String, True, False, Nil, Other } type = Type::Nil;
  std::int32_t intValue = 0;
  float floatValue = 0;
  std::string text{};
};

struct OscMessage {
  std::string address{};
  std::vector<OscArg> args{};
};

struct OscPacket {
  std::vector<OscMessage> messages{};  // pela ordem em que vieram
  int rejected = 0;                    // mensagens, elementos ou pacotes que se recusaram
};

// Lê um datagrama (uma mensagem ou um bundle). Os instantes dos bundles não contam: vale tudo "já".
OscPacket parseOsc(std::span<const std::uint8_t> packet);

// O argumento como texto: o número, o texto, "true"/"false"; vazio para Nil e Other.
std::string oscArgText(const OscArg& arg);

}  // namespace smartcg
