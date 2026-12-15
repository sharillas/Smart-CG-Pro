#include <doctest/doctest.h>

#include "engine_helpers.h"

TEST_CASE("API da entrada SDI: sem entrada pedida está fechada, e o que não serve é recusado") {
  EngineUnderTest engine;
  const QJsonObject status = engine.getJson("/api/input");
  CHECK(status["open"].toBool() == false);
  CHECK(status["requested"].isNull());
  CHECK(status["devices"].isArray());
  CHECK(engine.post("/api/input", "lixo").status == 400);
  CHECK(engine.post("/api/input", R"({"input":{"device":"um"}})").status == 400);
  // Sem placa com esse número (ou sem placas nenhumas): 422, e nada fica gravado.
  CHECK(engine.post("/api/input", R"({"input":{"device":99}})").status == 422);
  CHECK(engine.read("definicoes.json").find("\"input\"") == std::string::npos);
  CHECK(engine.post("/api/input", R"({"input":null})").status == 200);
  CHECK(engine.getJson("/api/input")["open"].toBool() == false);
}
