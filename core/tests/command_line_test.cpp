#include <doctest/doctest.h>
#include <smartcg/core/command_line.h>

using namespace smartcg;

TEST_CASE("argumentos simples passam como estão; os outros levam aspas à maneira do Windows") {
  CHECK(quoteWindowsArgument(L"--port") == L"--port");
  CHECK(quoteWindowsArgument(L"5700") == L"5700");
  CHECK(quoteWindowsArgument(L"") == L"\"\"");
  CHECK(quoteWindowsArgument(L"C:\\Smart CG Pro\\motor.exe") == L"\"C:\\Smart CG Pro\\motor.exe\"");
  CHECK(quoteWindowsArgument(L"diz \"olá\"") == L"\"diz \\\"olá\\\"\"");
  CHECK(quoteWindowsArgument(L"C:\\pasta com espaço\\") == L"\"C:\\pasta com espaço\\\\\"");   // a barra final dobra antes das aspas
  CHECK(quoteWindowsArgument(L"a\\\"b") == L"\"a\\\\\\\"b\"");                                // barra antes de aspas: dobra e escapa
  CHECK(quoteWindowsArgument(L"C:\\sem\\espacos\\") == L"C:\\sem\\espacos\\");
}

TEST_CASE("a linha de comandos junta o programa e os argumentos") {
  CHECK(buildWindowsCommandLine(L"C:\\Program Files\\Smart CG Pro\\smartcg-engine.exe", {L"--workspace", L"C:\\Users\\Ana Sousa\\Documents\\Smart CG Pro", L"--port", L"5700"}) ==
        L"\"C:\\Program Files\\Smart CG Pro\\smartcg-engine.exe\" --workspace \"C:\\Users\\Ana Sousa\\Documents\\Smart CG Pro\" --port 5700");
  CHECK(buildWindowsCommandLine(L"motor.exe", {}) == L"motor.exe");
}
