#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace smartcg {

// Põe um argumento entre aspas pelas regras do Windows (as de CommandLineToArgvW), se precisar.
std::wstring quoteWindowsArgument(std::wstring_view argument);

// A linha de comandos para CreateProcessW: o programa e os argumentos, cada um com as aspas necessárias.
std::wstring buildWindowsCommandLine(std::wstring_view program, const std::vector<std::wstring>& arguments);

}  // namespace smartcg
