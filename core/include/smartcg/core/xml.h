#pragma once

// Um leitor de XML mínimo, para as mensagens MOS: elementos, atributos, texto, CDATA, comentários, as entidades
// predefinidas e as numéricas. Não valida, não resolve espaços de nomes (o nome fica como veio) e recusa o que
// é grande ou fundo demais.

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace smartcg {

inline constexpr std::size_t kMaxXmlBytes = 4 * 1024 * 1024;
inline constexpr int kMaxXmlDepth = 64;
inline constexpr std::size_t kMaxXmlNodes = 50000;

struct XmlNode {
  std::string name{};
  std::string text{};  // o texto do próprio elemento; em branco se só tem filhos
  std::vector<std::pair<std::string, std::string>> attributes{};
  std::vector<XmlNode> children{};

  const XmlNode* child(std::string_view childName) const;          // o primeiro filho com esse nome
  std::string childText(std::string_view childName) const;         // o texto desse filho, sem espaços nas pontas; "" se não há
  std::vector<const XmlNode*> childrenNamed(std::string_view childName) const;
  const XmlNode* find(std::string_view descendant) const;          // o primeiro descendente com esse nome, em profundidade
  std::string attribute(std::string_view attributeName) const;     // "" se não há
  std::string trimmed() const;                                     // o texto sem espaços nas pontas
};

// Lança std::invalid_argument, com o motivo em português, se o texto não for XML bem formado com um só elemento raiz.
XmlNode parseXml(std::string_view text);

// Escapa & < > e aspas para pôr em texto ou atributos.
std::string xmlEscape(std::string_view text);

}  // namespace smartcg
