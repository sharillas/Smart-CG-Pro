// smartcg-guard: lança o motor e volta a lançá-lo se ele cair.
//
//   smartcg-guard.exe --engine <caminho do motor> --log-dir <pasta> -- <argumentos do motor>
//
// Sai com o código do motor quando ele fecha a pedido (0) ou por configuração (2); sai com 1 se o motor
// cair vezes demais em pouco tempo. Matar a guarda não mata o motor.

#include <smartcg/core/command_line.h>
#include <smartcg/core/restart_policy.h>

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::ofstream g_log;

std::string utf8(const std::wstring& text) {
  if (text.empty()) return {};
  const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<std::size_t>(length > 0 ? length : 0), '\0');
  if (length > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length, nullptr, nullptr);
  return out;
}

std::tm localNow() {
  const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm local{};
  localtime_s(&local, &now);
  return local;
}

void logLine(const std::wstring& text) {
  if (!g_log.is_open()) return;
  const std::tm now = localNow();
  char time[16];
  std::strftime(time, sizeof(time), "%H:%M:%S", &now);
  g_log << time << "  " << utf8(text) << '\n';
  g_log.flush();
}

void openLog(const std::filesystem::path& directory) {
  std::error_code ignored;
  std::filesystem::create_directories(directory, ignored);
  const std::tm now = localNow();
  char date[16];
  std::strftime(date, sizeof(date), "%Y-%m-%d", &now);
  g_log.open(directory / (std::string("guarda-") + date + ".log"), std::ios::app);
}

int usage() {
  std::fputs("uso: smartcg-guard --engine <caminho do motor> --log-dir <pasta> -- <argumentos do motor>\n", stderr);
  return smartcg::kExitConfig;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  std::wstring engine, logDir;
  std::vector<std::wstring> engineArguments;
  bool separatorSeen = false;
  for (int i = 1; i < argc; i++) {
    const std::wstring argument = argv[i];
    if (separatorSeen) engineArguments.push_back(argument);
    else if (argument == L"--") separatorSeen = true;
    else if (argument == L"--engine" && i + 1 < argc) engine = argv[++i];
    else if (argument == L"--log-dir" && i + 1 < argc) logDir = argv[++i];
    else return usage();
  }
  if (engine.empty() || logDir.empty() || !separatorSeen) return usage();

  // Sem caixas de erro do Windows: um motor que não arranca ou que rebenta tem de sair logo, para ser
  // relançado, em vez de ficar parado à espera de um clique. O motor herda este modo.
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

  openLog(logDir);
  const std::wstring commandLine = smartcg::buildWindowsCommandLine(engine, engineArguments);
  // Com consola, o motor escreve nela; sem consola (lançada pelo Studio), o motor também não abre nenhuma.
  const DWORD flags = GetConsoleWindow() ? 0 : CREATE_NO_WINDOW;

  smartcg::RestartPolicy policy;
  const auto started = std::chrono::steady_clock::now();
  for (;;) {
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    // O motor escreve para onde a guarda escreve, mesmo quando não há consola (saída redirecionada).
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process{};
    std::wstring line = commandLine;  // CreateProcessW pode escrever na linha
    if (!CreateProcessW(engine.c_str(), line.data(), nullptr, nullptr, TRUE, flags, nullptr, nullptr, &startup, &process)) {
      logLine(L"não consegui lançar o motor \"" + engine + L"\" (erro " + std::to_wstring(GetLastError()) + L")");
      std::fputs("smartcg-guard: nao consegui lancar o motor\n", stderr);
      return 1;
    }
    CloseHandle(process.hThread);
    logLine(L"motor lançado (processo " + std::to_wstring(process.dwProcessId) + L")");

    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hProcess);
    logLine(L"o motor saiu com o código " + std::to_wstring(static_cast<int>(exitCode)));

    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    switch (policy.onExit(static_cast<int>(exitCode), now)) {
      case smartcg::RestartPolicy::Decision::Stop:
        logLine(L"fim: o motor fechou a pedido ou por causa da configuração");
        return static_cast<int>(exitCode);
      case smartcg::RestartPolicy::Decision::GiveUp:
        logLine(L"desisto: o motor caiu vezes demais em pouco tempo");
        return 1;
      case smartcg::RestartPolicy::Decision::Restart:
        logLine(L"relanço o motor");
        Sleep(500);
        break;
    }
  }
}
