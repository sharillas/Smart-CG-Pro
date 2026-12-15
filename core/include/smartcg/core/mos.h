#pragma once

// MOS (Media Object Server), versão 2.8: o que o Smart CG Pro percebe de um sistema de redação (NCS) e como lhe
// responde. Aqui só há texto: ler mensagens, montar respostas, as codificações UTF-8 e UTF-16 e o corte do fluxo
// TCP em mensagens. A ação sobre o alinhamento está em mos_gateway.h; as ligações TCP, no motor.
// O que o motor aceita está em docs/MOS.md.

#include <smartcg/core/scene.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

// mos.json: o que se escuta e para quem. Começa desligado e só em 127.0.0.1.
struct MosConfig {
  bool enabled = false;
  std::string mosID = "smartcg.mos";
  std::vector<std::string> ncsIDs{};  // quem pode falar; vazio: qualquer um
  int upperPort = 10541;              // os alinhamentos (roCreate…)
  int lowerPort = 10540;              // os objetos: aqui só se responde aos batimentos e à identificação
  std::string bind = "127.0.0.1";
  std::string project = "MOS";        // o projeto onde ficam os alinhamentos do MOS
  std::vector<std::string> problems{};
};

// Lança std::invalid_argument se não for um objeto JSON; o resto lê-se com tolerância e o que se salta fica em `problems`.
MosConfig parseMosConfig(std::string_view json);

// Um item: um grafismo, com a cena e os textos que o `mosPayload` diz.
struct MosItem {
  std::string itemID{}, objID{}, slug{};
  std::string scene{};               // do payload; vazio: a cena é o objID
  std::optional<int> layer{};
  std::optional<double> duration{};
  std::string name{};                // do payload; vazio: o slug
  std::string key{};
  FieldValues fields{};
};

struct MosStory {
  std::string storyID{}, slug{};
  std::vector<MosItem> items{};
};

enum class MosKind {
  Heartbeat,
  ReqMachInfo,
  RoCreate,
  RoReplace,
  RoDelete,
  RoStoryAppend,
  RoStoryInsert,
  RoStoryReplace,
  RoStoryDelete,
  RoStoryMove,
  RoStorySwap,
  RoItemInsert,
  RoItemReplace,
  RoItemDelete,
  Ignored,      // uma mensagem de alinhamento que percebemos e a que respondemos OK sem fazer nada
  Unsupported,  // uma mensagem de alinhamento que não fazemos
  Other,        // o resto (as respostas do NCS às nossas): não leva resposta
};

struct MosMessage {
  MosKind kind = MosKind::Other;
  std::string name{};                  // o elemento, como veio
  std::string mosID{}, ncsID{}, messageID{};
  std::string roID{}, roSlug{};
  std::vector<MosStory> stories{};     // as histórias novas
  std::vector<std::string> storyIDs{};  // histórias visadas: ver docs/MOS.md
  std::string storyID{};               // as mensagens de itens: a história
  std::vector<std::string> itemIDs{};  // itens visados
  std::vector<MosItem> items{};        // os itens novos
};

// Lança std::invalid_argument se o texto não for XML, se a raiz não for <mos> ou se não trouxer nada.
MosMessage parseMosMessage(std::string_view xml);

// As respostas, já em UTF-8 e prontas a codificar. `ownID` é o mosID do Smart CG Pro.
std::string mosHeartbeatReply(const MosMessage& request, std::string_view ownID, std::string_view isoTime);
std::string mosMachInfoReply(const MosMessage& request, std::string_view ownID, std::string_view version, std::string_view isoTime);
// roAck: `status` "OK" ou o motivo do erro.
std::string mosAckReply(const MosMessage& request, std::string_view ownID, std::string_view status);

enum class MosEncoding { Utf8, Utf16BE, Utf16LE };
std::string mosToUtf8(std::string_view bytes, MosEncoding encoding);
std::string mosFromUtf8(std::string_view utf8, MosEncoding encoding);

// Corta o fluxo TCP em mensagens (<mos>…</mos>), percebendo a codificação pelos primeiros bytes
// (UTF-16 em big ou little endian, com ou sem BOM, ou UTF-8). Cada mensagem sai em UTF-8.
class MosStreamReader {
 public:
  std::vector<std::string> feed(std::string_view bytes);
  MosEncoding encoding() const { return encoding_; }
  bool overflowed() const { return overflowed_; }  // chegou lixo ou uma mensagem enorme: quem lê deve fechar a ligação

 private:
  std::string raw_{};   // bytes ainda por descodificar
  std::string text_{};  // UTF-8 ainda sem mensagem completa
  MosEncoding encoding_ = MosEncoding::Utf8;
  bool known_ = false;
  bool overflowed_ = false;
};

}  // namespace smartcg
