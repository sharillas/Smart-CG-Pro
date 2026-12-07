#include <smartcg/core/data.h>

#include <nlohmann/json.hpp>
#include <smartcg/core/rundown.h>

#include <algorithm>
#include <charconv>
#include <set>

namespace smartcg {
namespace {

using Json = nlohmann::json;

bool validUtf8(std::string_view s) {
  std::size_t i = 0;
  while (i < s.size()) {
    const auto c = static_cast<unsigned char>(s[i]);
    std::size_t extra = 0;
    if (c < 0x80) extra = 0;
    else if (c >= 0xC2 && c <= 0xDF) extra = 1;
    else if (c >= 0xE0 && c <= 0xEF) extra = 2;
    else if (c >= 0xF0 && c <= 0xF4) extra = 3;
    else return false;
    for (std::size_t k = 1; k <= extra; ++k)
      if (i + k >= s.size() || (static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
    i += extra + 1;
  }
  return true;
}

void appendUtf8(std::string& out, char32_t cp) {
  if (cp < 0x80) out.push_back(static_cast<char>(cp));
  else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
  else { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
}

// Windows-1252 para UTF-8: o que o Excel grava num PC português quando não se pede UTF-8.
std::string fromWindows1252(std::string_view s) {
  static constexpr char32_t high[32] = {0x20AC, 0x3F,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                                        0x2039, 0x0152, 0x3F,   0x017D, 0x3F,   0x3F,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                                        0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x3F,   0x017E, 0x0178};
  std::string out;
  for (char ch : s) {
    const auto c = static_cast<unsigned char>(ch);
    if (c < 0x80) out.push_back(ch);
    else if (c < 0xA0) appendUtf8(out, high[c - 0x80]);
    else appendUtf8(out, c);
  }
  return out;
}

std::string trimmed(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
  return std::string(s);
}

char detectDelimiter(std::string_view text) {
  std::size_t commas = 0, semicolons = 0, tabs = 0;
  bool quoted = false;
  for (char c : text) {
    if (c == '"') quoted = !quoted;
    else if (!quoted) {
      if (c == '\n') break;
      if (c == ',') ++commas;
      else if (c == ';') ++semicolons;
      else if (c == '\t') ++tabs;
    }
  }
  if (semicolons > commas && semicolons >= tabs) return ';';
  if (tabs > commas && tabs > semicolons) return '\t';
  return ',';
}

std::vector<std::vector<std::string>> splitCsv(std::string_view text, char delimiter) {
  std::vector<std::vector<std::string>> rows;
  std::vector<std::string> row;
  std::string cell;
  bool quoted = false, any = false;  // `any`: esta linha já tem alguma coisa (para saltar as em branco)
  const auto endCell = [&] { row.push_back(std::move(cell)); cell.clear(); };
  const auto endRow = [&] {
    endCell();
    if (!(row.size() == 1 && row[0].empty() && !any)) rows.push_back(std::move(row));
    row.clear();
    any = false;
  };
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (quoted) {
      if (c == '"') {
        if (i + 1 < text.size() && text[i + 1] == '"') { cell.push_back('"'); ++i; }
        else quoted = false;
      } else {
        cell.push_back(c);
      }
    } else if (c == '"' && cell.empty()) {
      quoted = true;
      any = true;
    } else if (c == delimiter) {
      any = true;
      endCell();
    } else if (c == '\r' || c == '\n') {
      if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
      endRow();
    } else {
      any = true;
      cell.push_back(c);
    }
  }
  if (any || !cell.empty() || !row.empty()) endRow();
  return rows;
}

std::string numberText(const Json& j) {
  if (j.is_number_integer()) return std::to_string(j.get<long long>());
  if (j.is_number_unsigned()) return std::to_string(j.get<unsigned long long>());
  char buffer[48];
  const auto result = std::to_chars(buffer, buffer + sizeof buffer, j.get<double>());
  return std::string(buffer, result.ptr);
}

void walk(const Json& j, const std::string& path, int depth, DataTable& out) {
  if (depth > kMaxJsonDepth) throw DataError("o JSON tem níveis a mais");
  const auto put = [&](const std::string& key, std::string value) {
    if (out.size() >= kMaxDataPaths && !out.count(key)) throw DataError("a fonte tem valores a mais (o máximo é " + std::to_string(kMaxDataPaths) + ")");
    out[key] = std::move(value);
  };
  if (j.is_object()) {
    for (auto it = j.begin(); it != j.end(); ++it) walk(it.value(), path.empty() ? it.key() : path + "." + it.key(), depth + 1, out);
  } else if (j.is_array()) {
    put(path.empty() ? "#" : path + ".#", std::to_string(j.size()));
    for (std::size_t i = 0; i < j.size(); ++i) walk(j[i], path + "[" + std::to_string(i + 1) + "]", depth + 1, out);
  } else if (j.is_string()) {
    put(path, j.get<std::string>());
  } else if (j.is_boolean()) {
    put(path, j.get<bool>() ? "true" : "false");
  } else if (j.is_number()) {
    put(path, numberText(j));
  } else {
    put(path, "");
  }
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

// O formato que se deduz do endereço; "" se nada o diz.
std::string formatFromLocation(const std::string& location) {
  std::string path = lower(location);
  const std::size_t query = path.find('?');
  const std::string queryText = query == std::string::npos ? "" : path.substr(query);
  if (query != std::string::npos) path.resize(query);
  const auto ends = [&](const char* suffix) { const std::string s(suffix); return path.size() >= s.size() && path.compare(path.size() - s.size(), s.size(), s) == 0; };
  if (ends(".csv") || ends(".tsv") || ends(".txt")) return "csv";
  if (ends(".json")) return "json";
  if (queryText.find("output=csv") != std::string::npos || queryText.find("format=csv") != std::string::npos) return "csv";
  return "";
}

}  // namespace

DataTable parseCsv(std::string_view text) {
  if (text.size() >= 3 && text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
  std::string converted;
  if (!validUtf8(text)) {
    converted = fromWindows1252(text);
    text = converted;
  }
  const auto rows = splitCsv(text, detectDelimiter(text));
  if (rows.empty()) throw DataError("o ficheiro está vazio");

  std::vector<std::pair<std::size_t, std::string>> columns;  // posição e nome, sem vazios nem repetidos
  std::set<std::string> seen;
  for (std::size_t i = 0; i < rows[0].size(); ++i) {
    std::string name = trimmed(rows[0][i]);
    if (name.empty() || !seen.insert(name).second) continue;
    columns.emplace_back(i, std::move(name));
  }
  const std::size_t dataRows = rows.size() - 1;
  if (dataRows * columns.size() + 1 > kMaxDataPaths) throw DataError("a fonte tem valores a mais (o máximo é " + std::to_string(kMaxDataPaths) + ")");

  DataTable out;
  for (std::size_t r = 1; r < rows.size(); ++r) {
    for (const auto& [index, name] : columns) {
      const std::string value = index < rows[r].size() ? rows[r][index] : std::string();
      out["[" + std::to_string(r) + "]." + name] = value;
      if (r == 1) out[name] = value;
    }
  }
  out["#"] = std::to_string(dataRows);
  return out;
}

DataTable parseJsonData(std::string_view text) {
  const Json root = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded()) throw DataError("o conteúdo não é JSON válido");
  if (!root.is_object() && !root.is_array()) throw DataError("o JSON tem de ser um objeto ou uma lista");
  DataTable out;
  walk(root, "", 0, out);
  return out;
}

SourcesConfig parseSources(std::string_view text) {
  const Json root = Json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded()) throw std::invalid_argument("o ficheiro das fontes não é JSON válido");
  if (!root.is_object()) throw std::invalid_argument("o ficheiro das fontes tem de ser um objeto JSON");
  SourcesConfig config;
  const auto list = root.find("sources");
  if (list == root.end()) return config;
  if (!list->is_array()) {
    config.problems.push_back("sources: tem de ser uma lista");
    return config;
  }
  std::set<std::string> ids;
  std::size_t number = 0;
  for (const Json& j : *list) {
    ++number;
    const auto reject = [&](const std::string& why) { config.problems.push_back("fonte " + std::to_string(number) + ": " + why); };
    if (config.sources.size() >= kMaxSources) {
      config.problems.push_back("só se leem as primeiras " + std::to_string(kMaxSources) + " fontes");
      break;
    }
    if (!j.is_object()) { reject("não é um objeto"); continue; }
    SourceSpec spec;
    const auto textOf = [&](const char* key) { const auto f = j.find(key); return f != j.end() && f->is_string() ? f->get<std::string>() : std::string(); };
    spec.id = textOf("id");
    if (!validId(spec.id)) { reject("\"id\" tem de ter só minúsculas, algarismos e hífenes (no máximo 48)"); continue; }
    if (!ids.insert(spec.id).second) { reject("o id \"" + spec.id + "\" já existe"); continue; }
    const std::string kind = textOf("kind");
    if (kind == "file") spec.kind = SourceSpec::Kind::File;
    else if (kind == "url") spec.kind = SourceSpec::Kind::Url;
    else { reject("\"kind\" é \"file\" ou \"url\""); continue; }
    spec.location = textOf("location");
    if (spec.location.empty() || spec.location.size() > 2048) { reject("falta \"location\""); continue; }
    if (spec.kind == SourceSpec::Kind::Url && spec.location.rfind("http://", 0) != 0 && spec.location.rfind("https://", 0) != 0) {
      reject("o endereço tem de ser http ou https");
      continue;
    }
    spec.format = textOf("format");
    if (spec.format.empty()) {
      spec.format = formatFromLocation(spec.location);
      if (spec.format.empty()) {
        if (spec.kind == SourceSpec::Kind::File) { reject("não sei se é CSV ou JSON: dá a extensão .csv ou .json, ou \"format\""); continue; }
        spec.format = "auto";
      }
    } else if (spec.format != "csv" && spec.format != "json" && spec.format != "auto") {
      reject("\"format\" é \"csv\", \"json\" ou \"auto\"");
      continue;
    }
    spec.interval = spec.kind == SourceSpec::Kind::File ? 2 : 30;
    if (const auto interval = j.find("interval"); interval != j.end()) {
      if (!interval->is_number()) { reject("\"interval\" tem de ser um número de segundos"); continue; }
      spec.interval = static_cast<int>(std::clamp(interval->get<double>(), 1.0, 3600.0));
    }
    config.sources.push_back(std::move(spec));
  }
  return config;
}

void DataStore::setTable(const std::string& id, DataTable table) {
  Entry& entry = sources_[id];
  entry.error.clear();
  if (entry.table != table) {
    entry.table = std::move(table);
    ++revision_;
  }
}

void DataStore::setError(const std::string& id, const std::string& error) { sources_[id].error = error.empty() ? "erro desconhecido" : error; }

const DataTable* DataStore::table(const std::string& id) const {
  const auto found = sources_.find(id);
  return found == sources_.end() ? nullptr : &found->second.table;
}

void DataStore::remove(const std::string& id) {
  if (sources_.erase(id) > 0) ++revision_;
}

namespace {

// Percorre os modelos de `text`: chama `onText` com o que está entre eles e `onRef` com cada referência.
template <typename OnText, typename OnRef>
void scanTemplates(std::string_view text, OnText onText, OnRef onRef) {
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t open = text.find("{{", at);
    if (open == std::string_view::npos) break;
    const std::size_t close = text.find("}}", open + 2);
    if (close == std::string_view::npos) break;
    const std::string ref = trimmed(text.substr(open + 2, close - open - 2));
    if (ref.empty() || ref.find_first_of("{\n") != std::string::npos) {  // não é um modelo: "{{" fica como texto
      onText(text.substr(at, open + 2 - at));
      at = open + 2;
      continue;
    }
    onText(text.substr(at, open - at));
    onRef(ref);
    at = close + 2;
  }
  onText(text.substr(std::min(at, text.size())));
}

}  // namespace

std::string DataStore::expand(std::string_view text, std::vector<std::string>* missing) const {
  std::string out;
  scanTemplates(
      text, [&](std::string_view piece) { out.append(piece); },
      [&](const std::string& ref) {
        const std::size_t split = ref.find_first_of(".[");
        const std::string id = ref.substr(0, split);
        std::string path = split == std::string::npos ? std::string() : ref.substr(split);
        if (!path.empty() && path[0] == '.') path.erase(0, 1);
        const auto source = sources_.find(id);
        if (source != sources_.end()) {
          const auto value = source->second.table.find(path);
          if (value != source->second.table.end()) {
            out.append(value->second);
            return;
          }
        }
        if (missing) missing->push_back(ref);
      });
  return out;
}

bool DataStore::hasTemplate(std::string_view text) {
  bool found = false;
  scanTemplates(text, [](std::string_view) {}, [&](const std::string&) { found = true; });
  return found;
}

std::vector<DataStore::Status> DataStore::status() const {
  std::vector<Status> out;
  for (const auto& [id, entry] : sources_) out.push_back({id, entry.error.empty(), entry.error, static_cast<int>(entry.table.size())});
  return out;
}

}  // namespace smartcg
