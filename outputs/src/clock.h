#pragma once

#include <chrono>

namespace smartcg {

// Dorme até ao instante dado com precisão melhor do que 1 ms.
void sleepUntil(std::chrono::steady_clock::time_point when);

}  // namespace smartcg
