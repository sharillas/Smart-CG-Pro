#include <smartcg/core/track.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace smartcg {

Track::Track(std::vector<Key> keys) : keys_(std::move(keys)) {
  for (std::size_t i = 0; i < keys_.size(); i++) {
    if (!std::isfinite(keys_[i].t) || !std::isfinite(keys_[i].v))
      throw std::invalid_argument("chave com valor que não é um número");
    if (i > 0 && keys_[i].t <= keys_[i - 1].t)
      throw std::invalid_argument("os tempos das chaves têm de ser crescentes");
  }
}

double Track::at(double t) const {
  if (keys_.empty()) return 0.0;
  if (t <= keys_.front().t) return keys_.front().v;
  if (t >= keys_.back().t) return keys_.back().v;
  // Primeira chave com tempo maior do que t; a anterior existe sempre.
  const auto next = std::upper_bound(keys_.begin(), keys_.end(), t, [](double value, const Key& k) { return value < k.t; });
  const Key& b = *next;
  const Key& a = *(next - 1);
  const double p = (t - a.t) / (b.t - a.t);
  return a.v + (b.v - a.v) * ease(b.ease, p);
}

}  // namespace smartcg
