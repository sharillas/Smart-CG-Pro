#include <doctest/doctest.h>
#include <smartcg/core/rosstalk.h>

using namespace smartcg;

TEST_CASE("RossTalk: GPI e CC dão a forma canónica, sem diferenças de maiúsculas nem de espaços") {
  CHECK(parseRossTalkLine("GPI 3") == "GPI 3");
  CHECK(parseRossTalkLine("  gpi   12  ") == "GPI 12");
  CHECK(parseRossTalkLine("CC 1:2:3") == "CC 1:2:3");
  CHECK(parseRossTalkLine("cc 01:002:3") == "CC 1:2:3");
}

TEST_CASE("RossTalk: o que não se percebe dá vazio") {
  CHECK(!parseRossTalkLine("").has_value());
  CHECK(!parseRossTalkLine("GPI").has_value());
  CHECK(!parseRossTalkLine("GPI x").has_value());
  CHECK(!parseRossTalkLine("GPI 0").has_value());
  CHECK(!parseRossTalkLine("GPI 1000").has_value());
  CHECK(!parseRossTalkLine("CC 1:2").has_value());
  CHECK(!parseRossTalkLine("CC 1:2:3:4").has_value());
  CHECK(!parseRossTalkLine("CC 1:2:-3").has_value());
  CHECK(!parseRossTalkLine("CC 1:2:99999").has_value());
  CHECK(!parseRossTalkLine("GPI 1 2").has_value());
  CHECK(!parseRossTalkLine("XYZ 1").has_value());
}

TEST_CASE("RossTalk: o leitor junta pedaços e separa por CR, LF ou CRLF") {
  RossTalkReader r;
  CHECK(r.feed("GPI").empty());
  const auto a = r.feed(" 1\r\nCC 1:1:2\nGPI 2\r");
  REQUIRE(a.size() == 3);
  CHECK(a[0] == "GPI 1");
  CHECK(a[1] == "CC 1:1:2");
  CHECK(a[2] == "GPI 2");
  CHECK(r.rejected() == 0);
}

TEST_CASE("RossTalk: linhas que não se percebem contam como recusadas e o resto segue") {
  RossTalkReader r;
  const auto a = r.feed("lixo\r\nGPI 5\r\n\r\n");  // a linha vazia não conta
  REQUIRE(a.size() == 1);
  CHECK(a[0] == "GPI 5");
  CHECK(r.rejected() == 1);
}

TEST_CASE("RossTalk: uma linha sem fim não enche a memória") {
  RossTalkReader r;
  CHECK(r.feed(std::string(kMaxRossTalkLine + 10, 'a')).empty());
  CHECK(r.rejected() == 1);
  CHECK(r.feed(std::string(5000, 'a')).empty());  // continua a deitar fora, sem contar outra vez
  CHECK(r.rejected() == 1);
  const auto a = r.feed("\r\nGPI 7\r\n");          // o fim da linha estragada devolve o leitor ao normal
  REQUIRE(a.size() == 1);
  CHECK(a[0] == "GPI 7");
}
