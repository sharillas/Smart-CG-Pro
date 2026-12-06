#pragma once

#include <string_view>

namespace smartcg {

enum class Easing { Linear, EaseIn, EaseOut, EaseInOut, Hold };

// Progresso de 0 a 1 segundo a curva. `t` fora de [0,1] é limitado.
double ease(Easing e, double t);

// "linear" "easeIn" "easeOut" "easeInOut" "hold"; lança std::invalid_argument.
Easing easingFromName(std::string_view name);
std::string_view easingName(Easing e);

}  // namespace smartcg
