#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>

// Uma pasta vazia só para um teste, apagada no fim.
struct TempDir {
  std::filesystem::path dir;
  TempDir() {
    static std::atomic<int> n{0};
    const auto tick = static_cast<long long>(std::chrono::steady_clock::now().time_since_epoch().count());
    dir = std::filesystem::temp_directory_path() / ("smartcg-teste-" + std::to_string(tick) + "-" + std::to_string(n++));
    std::filesystem::create_directories(dir);
  }
  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
};
