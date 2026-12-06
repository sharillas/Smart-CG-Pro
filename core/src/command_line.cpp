#include <smartcg/core/command_line.h>

namespace smartcg {

std::wstring quoteWindowsArgument(std::wstring_view argument) {
  if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) return std::wstring(argument);

  std::wstring quoted = L"\"";
  std::size_t backslashes = 0;
  for (const wchar_t c : argument) {
    if (c == L'\\') {
      backslashes++;
      continue;
    }
    if (c == L'"') {
      // As barras antes de aspas dobram, e as aspas levam mais uma.
      quoted.append(backslashes * 2 + 1, L'\\');
    } else {
      quoted.append(backslashes, L'\\');
    }
    backslashes = 0;
    quoted.push_back(c);
  }
  quoted.append(backslashes * 2, L'\\');  // as barras finais dobram, para não escaparem as aspas de fecho
  quoted.push_back(L'"');
  return quoted;
}

std::wstring buildWindowsCommandLine(std::wstring_view program, const std::vector<std::wstring>& arguments) {
  std::wstring line = quoteWindowsArgument(program);
  for (const std::wstring& argument : arguments) {
    line.push_back(L' ');
    line += quoteWindowsArgument(argument);
  }
  return line;
}

}  // namespace smartcg
