#pragma once

// Ajudas partilhadas por quem guarda coisas na pasta de trabalho (projetos, alinhamentos, cenas).
// Só para dentro do núcleo.

#include <smartcg/core/rundown.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>

namespace smartcg::store {

namespace fs = std::filesystem;

[[noreturn]] inline void fail(int status, const std::string& message) { throw RundownError(status, message); }

// Escreve para um ficheiro ao lado e troca-lhe o nome: nunca fica um ficheiro a meio.
inline bool writeAtomically(const fs::path& file, const std::string& content) {
  fs::path temp = file;
  temp += ".tmp";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out) return false;
  }
  std::error_code ec;
  fs::rename(temp, file, ec);
  if (ec) fs::remove(temp, ec);
  return !ec;
}

inline bool readFile(const fs::path& file, std::string& out) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return false;
  std::ostringstream buffer;
  buffer << in.rdbuf();
  out = buffer.str();
  return true;
}

// O nome de uma pasta ou ficheiro em UTF-8 (path::string() pode lançar no Windows com nomes fora da página de código).
inline std::string utf8(const fs::path& path) {
  const auto text = path.u8string();
  return std::string(text.begin(), text.end());
}

// Um nome em UTF-8 como caminho (no Windows, path(std::string) leria o texto na página de código do sistema).
inline fs::path fromUtf8(const std::string& name) { return fs::path(std::u8string(name.begin(), name.end())); }

// O nome sem espaços nas pontas; lança 400 se ficar vazio ou for comprido demais.
inline std::string cleanName(const std::string& name) {
  const auto first = name.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) fail(400, "falta o nome");
  const auto last = name.find_last_not_of(" \t\r\n");
  std::string clean = name.substr(first, last - first + 1);
  if (clean.size() > kMaxNameBytes) fail(400, "o nome é comprido demais");
  return clean;
}

// O primeiro de "base", "base-2", "base-3"… que `taken` não reconheça.
inline std::string freeId(const std::string& base, const std::function<bool(const std::string&)>& taken) {
  if (!taken(base)) return base;
  for (int n = 2; n < 10000; n++) {
    std::string suffix = "-" + std::to_string(n);
    std::string id = base.substr(0, 48 - suffix.size()) + suffix;
    if (!taken(id)) return id;
  }
  fail(500, "não consegui encontrar um nome de pasta livre");
}


inline bool lessByName(const std::string& a, const std::string& b) {
  const auto lower = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? static_cast<unsigned char>(c - 'A' + 'a') : c; };
  return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                                      [&](char x, char y) { return lower(static_cast<unsigned char>(x)) < lower(static_cast<unsigned char>(y)); });
}

// "20261206-183012", em UTC.
inline std::string stamp() {
  using namespace std::chrono;
  const auto now = floor<seconds>(system_clock::now());
  const auto day = floor<days>(now);
  const year_month_day date{day};
  const hh_mm_ss time{now - day};
  char text[32];
  std::snprintf(text, sizeof text, "%04d%02u%02u-%02d%02d%02d", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                static_cast<unsigned>(date.day()), static_cast<int>(time.hours().count()), static_cast<int>(time.minutes().count()),
                static_cast<int>(time.seconds().count()));
  return text;
}



// Move para a pasta do lixo, com a data à frente do nome. Nada é destruído. Lança 500 se o disco recusar.
inline void moveToTrash(const fs::path& trash, const fs::path& what, const std::string& label) {
  std::error_code ec;
  fs::create_directories(trash, ec);
  const std::string base = stamp() + "-" + label;
  fs::path target = trash / base;
  for (int n = 2; fs::exists(target, ec) && n < 10000; n++) target = trash / (base + "-" + std::to_string(n));
  fs::rename(what, target, ec);
  if (ec) fail(500, "não consegui mover para o lixo");
}

}  // namespace smartcg::store
