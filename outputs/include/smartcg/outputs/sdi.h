#pragma once

#include <smartcg/outputs/output.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace smartcg {

// Saídas por placa SDI (Blackmagic DeckLink). Este cabeçalho não depende do SDK da placa: quem o usa
// compila sempre; se o programa foi compilado sem o SDK, ou se o controlador não está instalado, as
// funções dizem-no em vez de falhar.

// Como a placa junta o grafismo ao vídeo.
enum class KeyerMode {
  External,  // fill num conector e key noutro, para um misturador
  Internal,  // a placa sobrepõe o grafismo ao sinal que lhe entra
};

inline constexpr int kMinSdiQueue = 2, kMaxSdiQueue = 6;

// O pedido de uma saída SDI.
struct SdiSpec {
  int device = 1;                  // número da placa, a partir de 1, pela ordem de listSdiDevices
  std::int64_t persistentId = 0;   // se não for 0, a placa procura-se primeiro por este identificador
  std::string format = "1080i50";  // um identificador de videoFormats()
  KeyerMode keyer = KeyerMode::External;
  bool straight = false;           // cor por multiplicar pelo alfa; por omissão vai premultiplied
  int queue = 3;                   // frames agendados à frente, de kMinSdiQueue a kMaxSdiQueue
  OutputColor color{};             // a norma de cor e a gama do sinal (por omissão Rec. 709 em gama total)
};

struct SdiDeviceInfo {
  int index = 0;                    // a partir de 1
  std::string name, model;          // "DeckLink Duo 2 (1)", "DeckLink Duo 2"
  std::int64_t persistentId = 0;    // 0 se a placa não o der
  bool externalKey = false, internalKey = false, referenceInput = false;
  std::vector<std::string> formats;  // os de videoFormats() que a placa faz com keyer, pela ordem da tabela
};

enum class SdiAvailability {
  Ok,
  NotBuilt,       // o programa foi compilado sem o SDK DeckLink
  DriverMissing,  // o controlador Desktop Video não está instalado
};

struct SdiDevices {
  SdiAvailability availability = SdiAvailability::NotBuilt;
  std::vector<SdiDeviceInfo> devices;  // só placas com saída e keyer
};

SdiDevices listSdiDevices();

// Abre a saída (já com start feito). Se não conseguir devolve nullptr e deixa o motivo em `problem`, em português.
std::unique_ptr<IOutput> openSdiOutput(GpuDevice& gpu, const SdiSpec& spec, std::string& problem);

}  // namespace smartcg
