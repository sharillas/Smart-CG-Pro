#include <smartcg/core/easing.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace smartcg {

double ease(Easing e, double t) {
  t = std::clamp(t, 0.0, 1.0);
  switch (e) {
    case Easing::Linear:
      return t;
    case Easing::EaseIn:
      return t * t * t;
    case Easing::EaseOut: {
      const double u = 1.0 - t;
      return 1.0 - u * u * u;
    }
    case Easing::EaseInOut: {
      if (t < 0.5) return 4.0 * t * t * t;
      const double u = -2.0 * t + 2.0;
      return 1.0 - u * u * u / 2.0;
    }
    case Easing::Hold:
      return t >= 1.0 ? 1.0 : 0.0;
  }
  return t;
}

Easing easingFromName(std::string_view name) {
  if (name == "linear") return Easing::Linear;
  if (name == "easeIn") return Easing::EaseIn;
  if (name == "easeOut") return Easing::EaseOut;
  if (name == "easeInOut") return Easing::EaseInOut;
  if (name == "hold") return Easing::Hold;
  throw std::invalid_argument("curva desconhecida: \"" + std::string(name) + "\"");
}

std::string_view easingName(Easing e) {
  switch (e) {
    case Easing::Linear:
      return "linear";
    case Easing::EaseIn:
      return "easeIn";
    case Easing::EaseOut:
      return "easeOut";
    case Easing::EaseInOut:
      return "easeInOut";
    case Easing::Hold:
      return "hold";
  }
  return "linear";
}

}  // namespace smartcg
