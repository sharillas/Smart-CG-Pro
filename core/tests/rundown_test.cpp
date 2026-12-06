#include <doctest/doctest.h>
#include <functional>
#include <nlohmann/json.hpp>
#include <smartcg/core/rundown.h>

using namespace smartcg;

namespace {
RundownItem oraculo(const std::string& nome) { return {.scene = "oraculo", .layer = 10, .fields = {{"f0", nome}}}; }
Rundown tres() {
  Rundown r{.name = "Sábado"};
  addItem(r, oraculo("Ana"), "", 20);
  addItem(r, oraculo("Bruno"), "", 20);
  addItem(r, oraculo("Carla"), "", 20);
  return r;
}
std::string ordem(const Rundown& r) {
  std::string s;
  for (const auto& item : r.items) s += item.fields.at("f0").substr(0, 1);
  return s;
}
int status(const std::function<void()>& f) {
  try { f(); } catch (const RundownError& e) { return e.status(); }
  return 200;
}
}  // namespace

TEST_CASE("os itens recebem ids seguidos que nunca se repetem") {
  Rundown r = tres();
  CHECK(r.items[0].id == "i1"); CHECK(r.items[2].id == "i3"); CHECK(r.next == 4);
  removeItem(r, "i3");
  CHECK(addItem(r, oraculo("Duarte"), "", 20) == "i4");
}

TEST_CASE("um item novo entra a seguir ao indicado, ou no fim") {
  Rundown r = tres();
  addItem(r, oraculo("Xavier"), "i1", 20);
  CHECK(ordem(r) == "AXBC");
  addItem(r, oraculo("Yara"), "não-existe", 20);
  CHECK(ordem(r) == "AXBCY");
}

TEST_CASE("mover traz o índice para dentro da lista") {
  Rundown r = tres();
  moveItem(r, "i1", 2); CHECK(ordem(r) == "BCA");
  moveItem(r, "i1", -5); CHECK(ordem(r) == "ABC");
  moveItem(r, "i2", 99); CHECK(ordem(r) == "ACB");
  CHECK(status([&] { moveItem(r, "i9", 0); }) == 404);
}

TEST_CASE("duplicar põe a cópia na linha seguinte, sem tecla") {
  Rundown r = tres();
  editItem(r, "i2", {.key = "F5", .duration = 4.0}, 20);
  const std::string copia = duplicateItem(r, "i2");
  CHECK(ordem(r) == "ABBC"); CHECK(r.items[2].id == copia);
  CHECK(r.items[2].key.empty()); CHECK(r.items[2].duration == 4.0); CHECK(r.items[1].key == "F5");
}

TEST_CASE("editar junta os campos e só muda o que vem") {
  Rundown r = tres();
  editItem(r, "i1", {.fields = FieldValues{{"f1", "Realizadora"}}}, 20);
  CHECK(r.items[0].fields.at("f0") == "Ana"); CHECK(r.items[0].fields.at("f1") == "Realizadora"); CHECK(r.items[0].layer == 10);
  editItem(r, "i1", {.name = "Abertura", .layer = 12}, 20);
  CHECK(r.items[0].name == "Abertura"); CHECK(r.items[0].layer == 12); CHECK(r.items[0].fields.size() == 2);
}

TEST_CASE("uma tecla serve um só item") {
  Rundown r = tres();
  editItem(r, "i1", {.key = "F5"}, 20);
  editItem(r, "i3", {.key = "F5"}, 20);
  CHECK(r.items[0].key.empty()); CHECK(r.items[2].key == "F5");
  RundownItem novo = oraculo("Dora"); novo.key = "F5";
  addItem(r, novo, "", 20);
  CHECK(r.items[2].key.empty()); CHECK(r.items[3].key == "F5");
}

TEST_CASE("valores que não servem são recusados e nada muda") {
  Rundown r = tres();
  CHECK(status([&] { editItem(r, "i1", {.layer = 0}, 20); }) == 400);
  CHECK(status([&] { editItem(r, "i1", {.layer = 21}, 20); }) == 400);
  CHECK(status([&] { editItem(r, "i1", {.key = "F13"}, 20); }) == 400);
  CHECK(status([&] { editItem(r, "i1", {.key = "Espaço"}, 20); }) == 400);
  CHECK(status([&] { editItem(r, "i1", {.duration = -1.0}, 20); }) == 400);
  CHECK(status([&] { editItem(r, "i1", {.name = std::string(kMaxNameBytes + 1, 'a')}, 20); }) == 400);
  CHECK(status([&] { editItem(r, "i1", {.fields = FieldValues{{"f0", std::string(kMaxFieldBytes + 1, 'a')}}}, 20); }) == 400);
  CHECK(status([&] { editItem(r, "i7", {.layer = 3}, 20); }) == 404);
  CHECK(status([&] { addItem(r, RundownItem{.scene = "", .layer = 10}, "", 20); }) == 400);
  CHECK(status([&] { addItem(r, RundownItem{.scene = "../fora", .layer = 10}, "", 20); }) == 400);
  CHECK(r.items[0].layer == 10); CHECK(r.items[0].key.empty()); CHECK(r.items.size() == 3);
}

TEST_CASE("um item não pode ter campos a mais") {
  Rundown r = tres();
  FieldValues muitos;
  for (std::size_t i = 0; i <= kMaxItemFields; i++) muitos["c" + std::to_string(i)] = "x";
  CHECK(status([&] { editItem(r, "i1", {.fields = muitos}, 20); }) == 400);
}

TEST_CASE("o alinhamento cheio recusa mais itens") {
  Rundown r;
  for (std::size_t i = 0; i < kMaxRundownItems; i++) addItem(r, oraculo("x"), "", 20);
  CHECK(status([&] { addItem(r, oraculo("y"), "", 20); }) == 409);
  CHECK(status([&] { duplicateItem(r, "i1"); }) == 409);
}

TEST_CASE("repor um item removido devolve-o ao sítio com o mesmo id") {
  Rundown r = tres();
  const RundownItem bruno = removeItem(r, "i2");
  CHECK(ordem(r) == "AC");
  insertItem(r, bruno, 1);
  CHECK(ordem(r) == "ABC"); CHECK(r.items[1].id == "i2");
  CHECK(status([&] { insertItem(r, bruno, 0); }) == 409);
}

TEST_CASE("repor um item cuja tecla já foi dada a outro repõe-no sem tecla") {
  Rundown r = tres();
  editItem(r, "i2", {.key = "F3"}, 20);
  const RundownItem bruno = removeItem(r, "i2");
  editItem(r, "i1", {.key = "F3"}, 20);
  insertItem(r, bruno, 1);
  CHECK(r.items[0].key == "F3"); CHECK(r.items[1].key.empty());
}

TEST_CASE("o alinhamento gravado lê-se de volta igual") {
  Rundown r = tres();
  editItem(r, "i2", {.name = "Convidado", .layer = 12, .key = "F7", .duration = 6.5}, 20);
  const Rundown lido = parseRundown(rundownJson(r));
  CHECK(lido.name == "Sábado"); CHECK(lido.next == 4); REQUIRE(lido.items.size() == 3);
  CHECK(lido.items[1].id == "i2"); CHECK(lido.items[1].name == "Convidado"); CHECK(lido.items[1].layer == 12);
  CHECK(lido.items[1].key == "F7"); CHECK(lido.items[1].duration == 6.5); CHECK(lido.items[1].fields.at("f0") == "Bruno");
  const auto j = nlohmann::json::parse(rundownJson(r));
  CHECK(j["format"] == "smartcg.rundown"); CHECK(j["version"] == 1);
}

TEST_CASE("um ficheiro que não é um alinhamento é recusado; itens estragados saltam-se") {
  CHECK(status([] { parseRundown(""); }) == 422);
  CHECK(status([] { parseRundown("{"); }) == 422);
  CHECK(status([] { parseRundown("[1,2]"); }) == 422);
  CHECK(status([] { parseRundown(R"({"format":"smartcg.scene","version":1})"); }) == 422);
  CHECK(status([] { parseRundown(R"({"format":"smartcg.rundown","version":2,"items":[]})"); }) == 422);
  const Rundown r = parseRundown(R"j({"format":"smartcg.rundown","version":1,"name":7,"next":"x","items":[
    {"id":"i1","scene":"oraculo","layer":10,"fields":{"f0":"Ana","f1":5}},
    {"id":"i1","scene":"oraculo"}, {"id":"../x","scene":"oraculo"}, {"id":"i2","scene":"../fora"}, 7, {"scene":"oraculo"},
    {"id":"i5","scene":"oraculo","layer":99,"key":"F99","duration":-3,"name":4},
    {"id":"i6","scene":"oraculo","key":"F2"}, {"id":"i8","scene":"oraculo","key":"F2"}
  ]})j");
  REQUIRE(r.items.size() == 4);
  CHECK(r.name.empty());
  CHECK(r.items[0].fields.size() == 1);                                       // o campo que não é texto salta-se
  CHECK(r.items[1].id == "i5"); CHECK(r.items[1].layer == 10); CHECK(r.items[1].key.empty()); CHECK(r.items[1].duration == 0);
  CHECK(r.items[2].key.empty()); CHECK(r.items[3].key == "F2");               // a tecla repetida fica com o último
  CHECK(r.next == 9);                                                          // nunca atrás do maior id que lá está
}

TEST_CASE("nomes de pasta seguros") {
  CHECK(slugFor("Sábado à Noite") == "sabado-a-noite");
  CHECK(slugFor("  Gala 2026 — Final!  ") == "gala-2026-final");
  CHECK(slugFor("ÇÃO ÉÊ Íï Õô Úü ñ") == "cao-ee-ii-oo-uu-n");
  CHECK(slugFor("") == "sem-nome"); CHECK(slugFor("***") == "sem-nome"); CHECK(slugFor("日本") == "sem-nome");
  CHECK(slugFor("CON") == "p-con"); CHECK(slugFor("com1") == "p-com1"); CHECK(slugFor("nul") == "p-nul");
  CHECK(slugFor(std::string(200, 'a')).size() == 40);
  CHECK(validId(slugFor("../../Windows")));
  CHECK(validId("gala-2026")); CHECK_FALSE(validId("")); CHECK_FALSE(validId("..")); CHECK_FALSE(validId("a/b"));
  CHECK_FALSE(validId("A")); CHECK_FALSE(validId(std::string(49, 'a'))); CHECK_FALSE(validId("a.b"));
}

TEST_CASE("o título de um item é o nome, ou o primeiro campo preenchido") {
  const std::vector<std::string> order{"f0", "f1"};
  RundownItem item{.scene = "oraculo", .fields = {{"f0", ""}, {"f1", "Diretora"}, {"a9", "fora da cena"}}};
  CHECK(itemTitle(item, order) == "Diretora");
  item.fields["f0"] = "Maria"; CHECK(itemTitle(item, order) == "Maria");
  item.name = "Abertura"; CHECK(itemTitle(item, order) == "Abertura");
  CHECK(itemTitle(RundownItem{.scene = "relogio"}, order) == "relogio");
  CHECK(itemTitle(RundownItem{.scene = "x", .fields = {{"z", "Zé"}}}, {}) == "Zé");
}

TEST_CASE("teclas válidas") {
  CHECK(validKey("")); CHECK(validKey("F1")); CHECK(validKey("F12"));
  CHECK_FALSE(validKey("F0")); CHECK_FALSE(validKey("F13")); CHECK_FALSE(validKey("f5")); CHECK_FALSE(validKey("F01")); CHECK_FALSE(validKey("F1 "));
}
