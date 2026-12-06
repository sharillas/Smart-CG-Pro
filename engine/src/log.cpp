#include "log.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <mutex>

namespace smartcg {
namespace {

std::mutex g_mutex;
std::ofstream g_file;

std::tm localNow() {
  const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm local{};
  localtime_s(&local, &now);
  return local;
}

}  // namespace

void openLog(const std::filesystem::path& directory, const std::string& prefix) {
  const std::tm now = localNow();
  char date[16];
  std::strftime(date, sizeof(date), "%Y-%m-%d", &now);
  const std::lock_guard lock(g_mutex);
  g_file.close();
  g_file.open(directory / (prefix + "-" + date + ".log"), std::ios::app);
}

void logLine(const std::string& text) {
  const std::tm now = localNow();
  char time[16];
  std::strftime(time, sizeof(time), "%H:%M:%S", &now);
  const std::lock_guard lock(g_mutex);
  if (g_file.is_open()) {
    g_file << time << "  " << text << '\n';
    g_file.flush();
  }
  std::fprintf(stderr, "%s  %s\n", time, text.c_str());
}

}  // namespace smartcg
