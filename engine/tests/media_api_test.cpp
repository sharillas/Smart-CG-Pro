#include <doctest/doctest.h>

#include <QDir>

#include "engine_helpers.h"

namespace {

// Define uma variável de ambiente enquanto o objeto existir; o motor, lançado a seguir, herda-a.
class EnvVar {
 public:
  EnvVar(const char* name, const QString& value) : name_(name) { qputenv(name, value.toLocal8Bit()); }
  ~EnvVar() { qunsetenv(name_); }

 private:
  const char* name_;
};

QJsonObject firstJob(EngineUnderTest& engine) {
  const QJsonArray jobs = engine.getJson("/api/media")["jobs"].toArray();
  return jobs.isEmpty() ? QJsonObject() : jobs.first().toObject();
}

}  // namespace

TEST_CASE("API da importação: sem ffmpeg diz-se logo, e os pedidos maus têm resposta clara") {
  TempWorkspace temp;
  EnvVar noFfmpeg("SMARTCG_FFMPEG", QDir::toNativeSeparators(temp.qpath() + "/nao-existe.exe"));
  EngineUnderTest engine;
  engine.write("entrada.mov", "x");
  const QString input = QString::fromStdString((engine.workspacePath() / "entrada.mov").generic_string());

  const QJsonObject start = engine.getJson("/api/media");
  CHECK(start["ffmpeg"].toBool() == false);
  CHECK(start["jobs"].toArray().isEmpty());

  CHECK(engine.post("/api/media", "lixo").status == 400);
  CHECK(engine.post("/api/media", R"({"scene":"oraculo-de-exemplo"})").status == 400);
  CHECK(engine.post("/api/media", QStringLiteral(R"({"scene":"nao-existe","file":"%1"})").arg(input)).status == 404);
  const HttpResult refused = engine.post("/api/media", QStringLiteral(R"({"scene":"oraculo-de-exemplo","file":"%1"})").arg(input));
  CHECK(refused.status == 400);
  CHECK(refused.body.contains("ffmpeg"));
  CHECK(engine.getJson("/api/media")["jobs"].toArray().isEmpty());
}

TEST_CASE("API da importação: converte para a pasta media da cena e o resultado toca") {
  TempWorkspace temp;
  // Um "ffmpeg" de brincar: copia um HAP pequeno para o último argumento, que é o ficheiro de saída.
  const QString fixture = QString::fromStdString((std::filesystem::path(TESTDATA_DIR) / "hap_dxt1.mov").string());
  temp.write("ffmpeg-falso.bat", "@echo off\r\nset LAST=\r\nfor %%a in (%*) do set LAST=%%~a\r\ncopy /y \"" + fixture.toStdString() + "\" \"%LAST%\" >nul\r\n");
  EnvVar fake("SMARTCG_FFMPEG", QDir::toNativeSeparators(temp.qpath() + "/ffmpeg-falso.bat"));
  EngineUnderTest engine;
  engine.write("stinger.mov", "nao-e-um-video-a-serio");
  const QString input = QString::fromStdString((engine.workspacePath() / "stinger.mov").generic_string());

  CHECK(engine.getJson("/api/media")["ffmpeg"].toBool() == true);
  const HttpResult accepted = engine.post("/api/media", QStringLiteral(R"({"scene":"oraculo-de-exemplo","file":"%1"})").arg(input));
  REQUIRE(accepted.status == 200);
  CHECK(QJsonDocument::fromJson(accepted.body).object()["job"].toInt() == 1);

  REQUIRE(waitUntil([&] { const QString state = firstJob(engine)["state"].toString(); return state == "pronto" || state == "falhou"; }, 20.0));
  const QJsonObject job = firstJob(engine);
  CHECK(job["state"].toString() == "pronto");
  CHECK(job["output"].toString() == "media/stinger.mov");
  CHECK(job["scene"].toString() == "oraculo-de-exemplo");
  CHECK(std::filesystem::exists(engine.workspacePath() / "cenas" / "oraculo-de-exemplo" / "media" / "stinger.mov"));
}

TEST_CASE("API da importação: um ffmpeg que falha deixa a razão na tarefa") {
  TempWorkspace temp;
  temp.write("ffmpeg-falso.bat", "@echo off\r\necho Invalid data found when processing input\r\nexit /b 1\r\n");
  EnvVar fake("SMARTCG_FFMPEG", QDir::toNativeSeparators(temp.qpath() + "/ffmpeg-falso.bat"));
  EngineUnderTest engine;
  engine.write("mau.mov", "x");
  const QString input = QString::fromStdString((engine.workspacePath() / "mau.mov").generic_string());
  REQUIRE(engine.post("/api/media", QStringLiteral(R"({"scene":"oraculo-de-exemplo","file":"%1"})").arg(input)).status == 200);
  REQUIRE(waitUntil([&] { return firstJob(engine)["state"].toString() == "falhou"; }, 20.0));
  CHECK(firstJob(engine)["message"].toString().contains("Invalid data found"));
}
