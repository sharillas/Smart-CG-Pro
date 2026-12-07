#include <doctest/doctest.h>
#include <smartcg/core/data.h>

#include <string>

using namespace smartcg;

TEST_CASE("CSV: a primeira linha dá os nomes; a primeira de dados também vale sem número") {
  const DataTable t = parseCsv("casa,fora,golos\nBenfica,Porto,2\nSporting,Braga,1\n");
  CHECK(t.at("casa") == "Benfica");
  CHECK(t.at("fora") == "Porto");
  CHECK(t.at("[1].casa") == "Benfica");
  CHECK(t.at("[2].casa") == "Sporting");
  CHECK(t.at("[2].golos") == "1");
  CHECK(t.at("#") == "2");
}

TEST_CASE("CSV: ponto e vírgula e tabulação, como o Excel português grava") {
  CHECK(parseCsv("a;b\n1;2\n").at("b") == "2");
  CHECK(parseCsv("a\tb\n1\t2\n").at("b") == "2");
}

TEST_CASE("CSV: aspas com vírgulas, aspas duplas e linhas dentro do campo") {
  const DataTable t = parseCsv("nome,nota\n\"Silva, Ana\",\"disse \"\"olá\"\"\"\n\"linha 1\nlinha 2\",x\n");
  CHECK(t.at("[1].nome") == "Silva, Ana");
  CHECK(t.at("[1].nota") == "disse \"olá\"");
  CHECK(t.at("[2].nome") == "linha 1\nlinha 2");
  CHECK(t.at("#") == "2");
}

TEST_CASE("CSV: CRLF, BOM, linhas em branco, células a menos e a mais") {
  const DataTable t = parseCsv("\xEF\xBB\xBF" "a,b\r\n1,2\r\n\r\n3\r\n4,5,6\r\n");
  CHECK(t.at("a") == "1");
  CHECK(t.at("[2].a") == "3");
  CHECK(t.at("[2].b").empty());      // faltava a célula
  CHECK(t.at("[3].b") == "5");       // a célula a mais ignora-se
  CHECK(t.at("#") == "3");
}

TEST_CASE("CSV: um ficheiro Windows-1252 (acentos do Excel) passa para UTF-8") {
  const DataTable t = parseCsv("nome\nJos\xE9 Concei\xE7\xE3o\n");
  CHECK(t.at("nome") == "José Conceição");
}

TEST_CASE("CSV: cabeçalhos vazios saltam-se, repetidos ficam com o primeiro, e espaços tiram-se") {
  const DataTable t = parseCsv(" a ,,a,b\n1,2,3,4\n");
  CHECK(t.at("a") == "1");
  CHECK(t.at("b") == "4");
  CHECK(t.size() == 5);  // a, b, [1].a, [1].b, #
}

TEST_CASE("CSV: vazio, só o cabeçalho ou demasiados valores") {
  CHECK_THROWS_AS(parseCsv(""), DataError);
  CHECK(parseCsv("a,b\n").at("#") == "0");
  std::string big = "a,b\n";
  for (std::size_t i = 0; i < kMaxDataPaths; ++i) big += "1,2\n";
  CHECK_THROWS_AS(parseCsv(big), DataError);
}

TEST_CASE("JSON: objetos com pontos, listas com [n] a partir de 1, e o tamanho das listas") {
  const DataTable t = parseJsonData(R"({"main":{"temp":21.5,"humidade":60},"nome":"Lisboa","ok":true,"nada":null,
                                       "noticias":[{"titulo":"A"},{"titulo":"B"}],"lista":[1,2,3]})");
  CHECK(t.at("main.temp") == "21.5");
  CHECK(t.at("main.humidade") == "60");
  CHECK(t.at("nome") == "Lisboa");
  CHECK(t.at("ok") == "true");
  CHECK(t.at("nada").empty());
  CHECK(t.at("noticias[2].titulo") == "B");
  CHECK(t.at("noticias.#") == "2");
  CHECK(t.at("lista[3]") == "3");
}

TEST_CASE("JSON: uma lista na raiz e texto que não é JSON") {
  const DataTable t = parseJsonData(R"([{"a":"x"},{"a":"y"}])");
  CHECK(t.at("[2].a") == "y");
  CHECK(t.at("#") == "2");
  CHECK_THROWS_AS(parseJsonData("isto nao"), DataError);
  CHECK_THROWS_AS(parseJsonData("42"), DataError);
}

TEST_CASE("JSON: profundidade e quantidade têm limite") {
  std::string deep, close;
  for (int i = 0; i < 100; ++i) { deep += "{\"a\":"; close += "}"; }
  CHECK_THROWS_AS(parseJsonData(deep + "1" + close), DataError);
  std::string many = "[";
  for (std::size_t i = 0; i < kMaxDataPaths + 5; ++i) many += (i ? ",1" : "1");
  CHECK_THROWS_AS(parseJsonData(many + "]"), DataError);
}

TEST_CASE("fontes.json: ficheiro e URL, com intervalos por omissão e formato deduzido") {
  const SourcesConfig c = parseSources(R"({"version":1,"sources":[
    {"id":"placar","kind":"file","location":"C:\\Evento\\placar.csv"},
    {"id":"meteo","kind":"url","location":"https://exemplo.pt/meteo.json","interval":60},
    {"id":"folha","kind":"url","location":"https://docs.google.com/x/pub?output=csv","format":"csv","interval":5000}
  ]})");
  CHECK(c.problems.empty());
  REQUIRE(c.sources.size() == 3);
  CHECK(c.sources[0].kind == SourceSpec::Kind::File); CHECK(c.sources[0].interval == 2); CHECK(c.sources[0].format == "csv");
  CHECK(c.sources[1].kind == SourceSpec::Kind::Url);  CHECK(c.sources[1].interval == 60); CHECK(c.sources[1].format == "json");
  CHECK(c.sources[2].interval == 3600);  // o máximo
  CHECK(c.sources[2].format == "csv");
}

TEST_CASE("fontes.json: fontes mal feitas saltam-se com o motivo") {
  const SourcesConfig c = parseSources(R"({"sources":[
    {"id":"Maiusculas","kind":"file","location":"a.csv"},
    {"id":"a","kind":"ftp","location":"ftp://x/a.csv"},
    {"id":"b","kind":"url","location":"ftp://x/b.csv"},
    {"id":"c","kind":"file","location":""},
    {"id":"d","kind":"file","location":"d.xml"},
    {"id":"e","kind":"file","location":"e.csv","format":"xml"},
    {"id":"ok","kind":"file","location":"ok.csv"},
    {"id":"ok","kind":"file","location":"outra.csv"},
    {"id":"f","kind":"file","location":"f.csv","interval":0},
    7
  ]})");
  REQUIRE(c.sources.size() == 2);
  CHECK(c.sources[0].id == "ok");
  CHECK(c.sources[1].id == "f");
  CHECK(c.sources[1].interval == 1);   // trazido para dentro do limite
  CHECK(c.problems.size() == 8);
  CHECK_THROWS_AS(parseSources("nope"), std::invalid_argument);
}

TEST_CASE("modelos: {{fonte.caminho}} no meio do texto, com e sem número de linha") {
  DataStore store;
  store.setTable("placar", parseCsv("casa,fora,golos\nBenfica,Porto,2\nSporting,Braga,1\n"));
  CHECK(store.expand("{{placar.casa}} - {{placar.fora}}") == "Benfica - Porto");
  CHECK(store.expand("2.ª: {{ placar[2].casa }}") == "2.ª: Sporting");
  CHECK(store.expand("sem modelos") == "sem modelos");
  CHECK(store.expand("").empty());
}

TEST_CASE("modelos: o que falta dá vazio e fica na lista dos que faltam") {
  DataStore store;
  store.setTable("placar", parseCsv("casa\nBenfica\n"));
  std::vector<std::string> missing;
  CHECK(store.expand("[{{placar.fora}}][{{outra.x}}]", &missing) == "[][]");
  REQUIRE(missing.size() == 2);
  CHECK(missing[0] == "placar.fora");
  CHECK(missing[1] == "outra.x");
}

TEST_CASE("modelos: chavetas soltas e referências estranhas ficam como estão") {
  DataStore store;
  store.setTable("a", parseCsv("x\n1\n"));
  CHECK(store.expand("{{a.x") == "{{a.x");        // sem fecho
  CHECK(store.expand("{{}}") == "{{}}");
  CHECK(store.expand("{ {a.x} }") == "{ {a.x} }");
  CHECK(store.expand("{{a.x}}}}") == "1}}");
  CHECK(DataStore::hasTemplate("olá {{a.x}}"));
  CHECK_FALSE(DataStore::hasTemplate("olá {a.x}"));
  CHECK_FALSE(DataStore::hasTemplate("{{a.x"));
}

TEST_CASE("modelos: o valor expandido não se volta a expandir") {
  DataStore store;
  store.setTable("a", parseCsv("x\n{{a.y}}\n"));
  CHECK(store.expand("{{a.x}}") == "{{a.y}}");
}

TEST_CASE("a revisão só sobe quando os valores mudam de facto") {
  DataStore store;
  const auto r0 = store.revision();
  store.setTable("a", parseCsv("x\n1\n"));
  const auto r1 = store.revision();
  CHECK(r1 > r0);
  store.setTable("a", parseCsv("x\n1\n"));   // o mesmo conteúdo
  CHECK(store.revision() == r1);
  store.setTable("a", parseCsv("x\n2\n"));
  CHECK(store.revision() > r1);
}

TEST_CASE("uma fonte com erro guarda o último valor bom e diz o problema") {
  DataStore store;
  store.setTable("a", parseCsv("x\n1\n"));
  const auto rev = store.revision();
  store.setError("a", "o ficheiro desapareceu");
  CHECK(store.expand("{{a.x}}") == "1");
  CHECK(store.revision() == rev);
  const auto status = store.status();
  REQUIRE(status.size() == 1);
  CHECK_FALSE(status[0].ok);
  CHECK(status[0].error == "o ficheiro desapareceu");
  CHECK(status[0].entries == 3);   // x, [1].x e #
  store.setTable("a", parseCsv("x\n1\n"));
  CHECK(store.status()[0].ok);
  CHECK(store.status()[0].error.empty());
}

TEST_CASE("remover uma fonte tira os valores e conta como mudança") {
  DataStore store;
  store.setTable("a", parseCsv("x\n1\n"));
  const auto rev = store.revision();
  store.remove("a");
  CHECK(store.revision() > rev);
  CHECK(store.expand("{{a.x}}").empty());
  CHECK(store.status().empty());
  store.remove("nao-existe");   // não rebenta
}

TEST_CASE("table() dá os valores de uma fonte, e nulo se ela não existe") {
  DataStore store;
  store.setTable("a", parseCsv("x\n1\n"));
  REQUIRE(store.table("a") != nullptr);
  CHECK(store.table("a")->at("x") == "1");
  CHECK(store.table("b") == nullptr);
}
