#include <smartcg/core/rosstalk.h>

#include <algorithm>
#include <cctype>
#include <charconv>

namespace smartcg {
namespace {

std::vector<std::string_view> split(std::string_view text, char separator, bool collapse) {
  std::vector<std::string_view> parts;
  std::size_t start = 0;
  while (start <= text.size()) {
    std::size_t end = text.find(separator, start);
    if (end == std::string_view::npos) end = text.size();
    if (!collapse || end > start) parts.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return parts;
}

std::optional<int> number(std::string_view text, int maxValue) {
  if (text.empty() || text.size() > 5) return std::nullopt;
  for (char c : text)
    if (!std::isdigit(static_cast<unsigned char>(c))) return std::nullopt;
  int value = 0;
  std::from_chars(text.data(), text.data() + text.size(), value);
  if (value > maxValue) return std::nullopt;
  return value;
}

}  // namespace

std::optional<std::string> parseRossTalkLine(std::string_view line) {
  while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) line.remove_prefix(1);
  while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.remove_suffix(1);
  const auto words = split(line, ' ', true);
  if (words.size() != 2) return std::nullopt;
  std::string command(words[0]);
  std::transform(command.begin(), command.end(), command.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

  if (command == "GPI") {
    const auto n = number(words[1], 999);
    if (!n || *n < 1) return std::nullopt;
    return "GPI " + std::to_string(*n);
  }
  if (command == "CC") {
    const auto parts = split(words[1], ':', false);
    if (parts.size() != 3) return std::nullopt;
    const auto bank = number(parts[0], 9999), page = number(parts[1], 9999), item = number(parts[2], 9999);
    if (!bank || !page || !item) return std::nullopt;
    return "CC " + std::to_string(*bank) + ":" + std::to_string(*page) + ":" + std::to_string(*item);
  }
  return std::nullopt;
}

std::vector<std::string> RossTalkReader::feed(std::string_view bytes) {
  std::vector<std::string> commands;
  for (char c : bytes) {
    if (c == '\r' || c == '\n') {
      if (discarding_) {
        discarding_ = false;
      } else if (!line_.empty()) {
        if (const auto parsed = parseRossTalkLine(line_)) commands.push_back(*parsed);
        else ++rejected_;
      }
      line_.clear();
      continue;
    }
    if (discarding_) continue;
    if (line_.size() >= kMaxRossTalkLine) {
      ++rejected_;
      discarding_ = true;
      line_.clear();
      continue;
    }
    line_.push_back(c);
  }
  return commands;
}

}  // namespace smartcg
