#include <doctest/doctest.h>
#include <smartcg/core/xml.h>

#include <stdexcept>
#include <string>

using namespace smartcg;

TEST_CASE("xml: elementos, atributos e texto") {
  const XmlNode root = parseXml(R"(<?xml version="1.0"?><!-- nota --><a x="1" y='dois'><b>texto</b><c/><b> segundo </b></a>)");
  CHECK(root.name == "a");
  CHECK(root.attribute("x") == "1");
  CHECK(root.attribute("y") == "dois");
  CHECK(root.attribute("z").empty());
  REQUIRE(root.children.size() == 3);
  CHECK(root.childText("b") == "texto");
  CHECK(root.childrenNamed("b").size() == 2);
  CHECK(root.childrenNamed("b")[1]->trimmed() == "segundo");
  CHECK(root.child("c") != nullptr);
  CHECK(root.child("d") == nullptr);
}

TEST_CASE("xml: o espaço entre filhos não é texto; o texto com filhos mistura-se") {
  const XmlNode root = parseXml("<a>\n  <b>1</b>\n  <b>2</b>\n</a>");
  CHECK(root.text.empty());
  CHECK(root.children.size() == 2);
}

TEST_CASE("xml: entidades, CDATA e UTF-8") {
  const XmlNode root = parseXml("<a>Jo&#227;o &amp; Maria &lt;3 &#x41;<![CDATA[<cru> & ]]>é</a>");
  CHECK(root.text == "João & Maria <3 A<cru> & é");
  CHECK(parseXml("<a b=\"&quot;x&quot;\"/>").attribute("b") == "\"x\"");
  CHECK(parseXml("<a>&desconhecida; &</a>").text == "&desconhecida; &");
}

TEST_CASE("xml: find procura em profundidade") {
  const XmlNode root = parseXml("<a><b><c><d>fundo</d></c></b><d>perto</d></a>");
  REQUIRE(root.find("d"));
  CHECK(root.find("d")->trimmed() == "fundo");
  CHECK(root.find("x") == nullptr);
}

TEST_CASE("xml: o que está mal formado dá erro") {
  for (const char* text : {"", "texto", "<a>", "<a></b>", "<a><b></a></b>", "<a x=1/>", "<a x=\"1/>", "<a/><b/>", "<a>&", "<a><![CDATA[x</a>", "<a><!-- x</a>"})
    CHECK_THROWS_AS(parseXml(text), std::invalid_argument);
}

TEST_CASE("xml: limites de profundidade e de tamanho") {
  std::string deep;
  for (int i = 0; i < 100; i++) deep += "<a>";
  for (int i = 0; i < 100; i++) deep += "</a>";
  CHECK_THROWS_AS(parseXml(deep), std::invalid_argument);
  CHECK_THROWS_AS(parseXml(std::string(kMaxXmlBytes + 1, ' ')), std::invalid_argument);
}

TEST_CASE("xml: xmlEscape") { CHECK(xmlEscape("a<b>&\"c\"") == "a&lt;b&gt;&amp;&quot;c&quot;"); }
