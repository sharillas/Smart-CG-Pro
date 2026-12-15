#include <doctest/doctest.h>
#include <smartcg/core/mos.h>

#include <stdexcept>
#include <string>

using namespace smartcg;

namespace {

const char* kCreate = R"(<mos><mosID>smartcg.mos</mosID><ncsID>enps</ncsID><messageID>7</messageID>
<roCreate><roID>RO1</roID><roSlug>Jornal das 20</roSlug>
 <story><storyID>S1</storyID><storySlug>Abertura</storySlug>
  <item><itemID>I1</itemID><objID>oraculo</objID><itemSlug>Maria</itemSlug>
   <mosExternalMetadata><mosPayload><scene>oraculo</scene><layer>11</layer><duration>6.5</duration>
     <field id="f0">João &amp; Maria</field><f1>Diretora</f1></mosPayload></mosExternalMetadata></item></story>
 <story><storyID>S2</storyID><storySlug>Meteo</storySlug>
  <item><itemID>I2</itemID><objID>marcador</objID></item></story>
</roCreate></mos>)";

}  // namespace

TEST_CASE("mos: roCreate com o payload") {
  const MosMessage m = parseMosMessage(kCreate);
  CHECK(m.kind == MosKind::RoCreate);
  CHECK(m.mosID == "smartcg.mos"); CHECK(m.ncsID == "enps"); CHECK(m.messageID == "7");
  CHECK(m.roID == "RO1"); CHECK(m.roSlug == "Jornal das 20");
  REQUIRE(m.stories.size() == 2);
  CHECK(m.stories[0].storyID == "S1"); CHECK(m.stories[0].slug == "Abertura");
  REQUIRE(m.stories[0].items.size() == 1);
  const MosItem& item = m.stories[0].items[0];
  CHECK(item.itemID == "I1"); CHECK(item.objID == "oraculo"); CHECK(item.slug == "Maria"); CHECK(item.scene == "oraculo");
  REQUIRE(item.layer.has_value()); CHECK(*item.layer == 11);
  REQUIRE(item.duration.has_value()); CHECK(*item.duration == doctest::Approx(6.5));
  CHECK(item.fields.at("f0") == "João & Maria"); CHECK(item.fields.at("f1") == "Diretora");
  const MosItem& bare = m.stories[1].items[0];
  CHECK(bare.scene.empty()); CHECK(bare.objID == "marcador"); CHECK(!bare.layer); CHECK(bare.fields.empty());
}

TEST_CASE("mos: payload com <fields>, nome e tecla; valores que não servem ficam de fora") {
  const MosMessage m = parseMosMessage(
      "<mos><roItemInsert><roID>R</roID><storyID>S</storyID><itemID>I0</itemID><item><itemID>N</itemID><objID>x</objID><mosPayload>"
      "<name>Titulo</name><key>F2</key><layer>abc</layer><duration>x</duration><fields><field name=\"a\">1</field><b>2</b></fields></mosPayload></item></roItemInsert></mos>");
  CHECK(m.kind == MosKind::RoItemInsert);
  CHECK(m.storyID == "S"); CHECK(m.itemIDs == std::vector<std::string>{"I0"});
  REQUIRE(m.items.size() == 1);
  CHECK(m.items[0].name == "Titulo"); CHECK(m.items[0].key == "F2");
  CHECK(!m.items[0].layer); CHECK(!m.items[0].duration);
  CHECK(m.items[0].fields.at("a") == "1"); CHECK(m.items[0].fields.at("b") == "2");
}

TEST_CASE("mos: as mensagens de histórias") {
  CHECK(parseMosMessage("<mos><roStoryAppend><roID>R</roID><story><storyID>A</storyID></story></roStoryAppend></mos>").kind == MosKind::RoStoryAppend);
  const MosMessage ins = parseMosMessage("<mos><roStoryInsert><roID>R</roID><storyID>S2</storyID><story><storyID>A</storyID></story></roStoryInsert></mos>");
  CHECK(ins.kind == MosKind::RoStoryInsert); CHECK(ins.storyIDs == std::vector<std::string>{"S2"}); CHECK(ins.stories.size() == 1);
  const MosMessage rep = parseMosMessage("<mos><roStoryReplace><roID>R</roID><storyID>S2</storyID><story><storyID>B</storyID></story></roStoryReplace></mos>");
  CHECK(rep.kind == MosKind::RoStoryReplace);
  const MosMessage del = parseMosMessage("<mos><roStoryDelete><roID>R</roID><storyID>S1</storyID><storyID>S2</storyID></roStoryDelete></mos>");
  CHECK(del.kind == MosKind::RoStoryDelete); CHECK(del.storyIDs.size() == 2);
  const MosMessage mv = parseMosMessage("<mos><roStoryMove><roID>R</roID><storyID>S1</storyID><storyID>S3</storyID></roStoryMove></mos>");
  CHECK(mv.kind == MosKind::RoStoryMove); CHECK(mv.storyIDs == (std::vector<std::string>{"S1", "S3"}));
  CHECK(parseMosMessage("<mos><roStorySwap><roID>R</roID><storyID>S1</storyID><storyID>S3</storyID></roStorySwap></mos>").kind == MosKind::RoStorySwap);
  CHECK(parseMosMessage("<mos><roDelete><roID>R</roID></roDelete></mos>").kind == MosKind::RoDelete);
}

TEST_CASE("mos: roElementAction traduz-se nas outras mensagens") {
  const auto action = [](const char* body) { return parseMosMessage(std::string("<mos><roElementAction ") + body + "</roElementAction></mos>"); };
  const MosMessage insert = action("operation=\"INSERT\"><roID>R</roID><element_target><storyID>S2</storyID></element_target><element_source><story><storyID>N</storyID></story></element_source>");
  CHECK(insert.kind == MosKind::RoStoryInsert); CHECK(insert.storyIDs == std::vector<std::string>{"S2"}); CHECK(insert.stories.size() == 1);
  CHECK(action("operation=\"INSERT\"><roID>R</roID><element_target></element_target><element_source><story><storyID>N</storyID></story></element_source>").kind == MosKind::RoStoryAppend);
  CHECK(action("operation=\"REPLACE\"><roID>R</roID><element_target><storyID>S2</storyID></element_target><element_source><story><storyID>N</storyID></story></element_source>").kind == MosKind::RoStoryReplace);
  CHECK(action("operation=\"DELETE\"><roID>R</roID><element_target><storyID>S2</storyID></element_target>").kind == MosKind::RoStoryDelete);
  const MosMessage move = action("operation=\"MOVE\"><roID>R</roID><element_target><storyID>S3</storyID></element_target><element_source><storyID>S1</storyID></element_source>");
  CHECK(move.kind == MosKind::RoStoryMove); CHECK(move.storyIDs == (std::vector<std::string>{"S1", "S3"}));
  const MosMessage item = action("operation=\"REPLACE\"><roID>R</roID><element_target><storyID>S2</storyID><itemID>I2</itemID></element_target><element_source><item><itemID>I9</itemID></item></element_source>");
  CHECK(item.kind == MosKind::RoItemReplace); CHECK(item.storyID == "S2"); CHECK(item.itemIDs == std::vector<std::string>{"I2"}); CHECK(item.items.size() == 1);
  CHECK(action("operation=\"DELETE\"><roID>R</roID><element_target><storyID>S2</storyID><itemID>I2</itemID></element_target>").kind == MosKind::RoItemDelete);
  CHECK(action("operation=\"SWAP\"><roID>R</roID><element_target><storyID>S2</storyID><itemID>I2</itemID></element_target><element_source><itemID>I3</itemID></element_source>").kind == MosKind::Unsupported);
}

TEST_CASE("mos: heartbeat, identificação, ignoradas, desconhecidas e respostas do NCS") {
  CHECK(parseMosMessage("<mos><mosID>a</mosID><ncsID>b</ncsID><heartbeat><time>x</time></heartbeat></mos>").kind == MosKind::Heartbeat);
  CHECK(parseMosMessage("<mos><reqMachInfo/></mos>").kind == MosKind::ReqMachInfo);
  CHECK(parseMosMessage("<mos><roReadyToAir><roID>R</roID><roAir>READY</roAir></roReadyToAir></mos>").kind == MosKind::Ignored);
  CHECK(parseMosMessage("<mos><roMetadataReplace><roID>R</roID></roMetadataReplace></mos>").kind == MosKind::Ignored);
  CHECK(parseMosMessage("<mos><roStorySend><roID>R</roID></roStorySend></mos>").kind == MosKind::Unsupported);
  CHECK(parseMosMessage("<mos><roAck><roID>R</roID><roStatus>OK</roStatus></roAck></mos>").kind == MosKind::Other);
  CHECK(parseMosMessage("<mos><listMachInfo/></mos>").kind == MosKind::Other);
  CHECK_THROWS_AS(parseMosMessage("<naomos/>"), std::invalid_argument);
  CHECK_THROWS_AS(parseMosMessage("<mos><mosID>a</mosID></mos>"), std::invalid_argument);
  CHECK_THROWS_AS(parseMosMessage("<mos><heartbeat>"), std::invalid_argument);
}

TEST_CASE("mos: as respostas") {
  const MosMessage request = parseMosMessage(kCreate);
  const std::string ack = mosAckReply(request, "smartcg.mos", "OK");
  CHECK(ack == "<mos><mosID>smartcg.mos</mosID><ncsID>enps</ncsID><messageID>7</messageID><roAck><roID>RO1</roID><roStatus>OK</roStatus></roAck></mos>");
  CHECK(mosAckReply(request, "x", "a<b").find("a&lt;b") != std::string::npos);
  const std::string beat = mosHeartbeatReply(request, "smartcg.mos", "2026-12-15T15:00:00");
  CHECK(beat.find("<heartbeat><time>2026-12-15T15:00:00</time></heartbeat>") != std::string::npos);
  const std::string info = mosMachInfoReply(request, "smartcg.mos", "0.9.0", "2026-12-15T15:00:00");
  CHECK(info.find("<swRev>0.9.0</swRev>") != std::string::npos);
  CHECK(info.find("<mosProfile number=\"2\">YES</mosProfile>") != std::string::npos);
  CHECK(info.find("<mosProfile number=\"3\">NO</mosProfile>") != std::string::npos);
  CHECK_NOTHROW(parseMosMessage(ack));   // as respostas são XML que nós percebemos
  CHECK_NOTHROW(parseMosMessage(info));
}

TEST_CASE("mos: codificações UTF-8 e UTF-16") {
  const std::string text = "<mos>João 😀 é</mos>";
  for (const MosEncoding encoding : {MosEncoding::Utf8, MosEncoding::Utf16BE, MosEncoding::Utf16LE})
    CHECK(mosToUtf8(mosFromUtf8(text, encoding), encoding) == text);
  const std::string be = mosFromUtf8("<", MosEncoding::Utf16BE), le = mosFromUtf8("<", MosEncoding::Utf16LE);
  CHECK(be == std::string("\0<", 2)); CHECK(le == std::string("<\0", 2));
  CHECK(mosToUtf8(std::string("\xFE\xFF\0<", 4), MosEncoding::Utf16BE) == "<");  // o BOM sai
}

TEST_CASE("mos: o fluxo corta-se em mensagens, em qualquer codificação e aos bocados") {
  const std::string one = "<mos><heartbeat/></mos>", two = "<mos><reqMachInfo/></mos>";
  for (const MosEncoding encoding : {MosEncoding::Utf8, MosEncoding::Utf16BE, MosEncoding::Utf16LE}) {
    const std::string wire = mosFromUtf8(one + "\n" + two, encoding);
    MosStreamReader reader;
    std::vector<std::string> got;
    for (std::size_t i = 0; i < wire.size(); i += 5)  // a ingerir 5 bytes de cada vez: cortes a meio de caracteres
      for (std::string& m : reader.feed(wire.substr(i, 5))) got.push_back(std::move(m));
    REQUIRE(got.size() == 2);
    CHECK(got[0] == one); CHECK(got[1] == two);
    CHECK(reader.encoding() == encoding);
    CHECK(!reader.overflowed());
  }
  MosStreamReader both;  // as duas de uma vez
  CHECK(both.feed(one + two).size() == 2);
}

TEST_CASE("mos: UTF-16 com BOM e um par de substitutos partido ao meio") {
  const std::string wire = std::string("\xFF\xFE", 2) + mosFromUtf8("<mos>😀</mos>", MosEncoding::Utf16LE);
  MosStreamReader reader;
  std::vector<std::string> got;
  for (const char byte : wire)
    for (std::string& m : reader.feed(std::string_view(&byte, 1))) got.push_back(std::move(m));
  REQUIRE(got.size() == 1);
  CHECK(got[0] == "<mos>😀</mos>");
}

TEST_CASE("mos: lixo sem fim fecha o fluxo") {
  MosStreamReader reader;
  const std::string junk(1024 * 1024, 'x');
  for (int i = 0; i < 6 && !reader.overflowed(); i++) reader.feed(junk);
  CHECK(reader.overflowed());
}

TEST_CASE("mos: mos.json") {
  const MosConfig config = parseMosConfig(R"({"enabled":true,"mosID":"cg.mos","ncsIDs":["enps","ncs2"],"upperPort":20541,"lowerPort":20540,"bind":"0.0.0.0","project":"Redação"})");
  CHECK(config.enabled); CHECK(config.mosID == "cg.mos"); CHECK(config.ncsIDs.size() == 2);
  CHECK(config.upperPort == 20541); CHECK(config.lowerPort == 20540); CHECK(config.bind == "0.0.0.0"); CHECK(config.project == "Redação");
  CHECK(config.problems.empty());
  const MosConfig defaults = parseMosConfig("{}");
  CHECK(!defaults.enabled); CHECK(defaults.upperPort == 10541); CHECK(defaults.lowerPort == 10540); CHECK(defaults.bind == "127.0.0.1"); CHECK(defaults.project == "MOS");
  const MosConfig bad = parseMosConfig(R"({"enabled":"sim","upperPort":70000,"lowerPort":10541,"ncsIDs":3,"mosID":""})");
  CHECK(!bad.enabled); CHECK(bad.problems.size() >= 4);
  CHECK(bad.upperPort != bad.lowerPort);
  CHECK_THROWS_AS(parseMosConfig("[]"), std::invalid_argument);
  CHECK_THROWS_AS(parseMosConfig("não json"), std::invalid_argument);
}
