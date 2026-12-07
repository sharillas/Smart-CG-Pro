#pragma once

// Tally TSL UMD 3.1 sobre UDP: pacotes de 18 bytes (endereço, tallies e 16 letras de texto). O misturador repete
// o estado de poucos em poucos segundos, por isso o TallyTracker só diz o que mudou.

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace smartcg {

inline constexpr std::size_t kTslPacket = 18;
inline constexpr std::size_t kMaxTslDisplays = 64;  // por datagrama

struct TslDisplay {
  int address = 0;                 // 0 a 126
  std::array<bool, 4> tally{};     // tally[0] é o 1 (programa, normalmente) e tally[1] o 2 (antevisão)
  std::string text{};
};

struct TslPacket {
  std::vector<TslDisplay> displays{};
  int rejected = 0;
};

TslPacket parseTsl31(std::span<const std::uint8_t> datagram);

struct TallyEvent {
  int source = 0;  // o endereço do ecrã
  int lamp = 1;    // 1 a 4
  bool on = false;
};

class TallyTracker {
 public:
  // Os tallies que mudaram desde a última vez. Um ecrã visto pela primeira vez só dispara pelos acesos.
  std::vector<TallyEvent> update(const TslPacket& packet);

 private:
  std::map<int, std::array<bool, 4>> last_{};
};

}  // namespace smartcg
