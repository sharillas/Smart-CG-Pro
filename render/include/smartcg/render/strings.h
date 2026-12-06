#pragma once

#include <string>
#include <string_view>

namespace smartcg {

// UTF-8 → UTF-16. Bytes inválidos passam a U+FFFD.
std::wstring widen(std::string_view utf8);

// UTF-16 → UTF-8.
std::string narrow(std::wstring_view utf16);

}  // namespace smartcg
