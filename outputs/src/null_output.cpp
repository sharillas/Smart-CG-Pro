#include <smartcg/outputs/null_output.h>

#include <cstdio>

#include "clock.h"

namespace smartcg {

using Clock = std::chrono::steady_clock;

NullOutput::NullOutput(FrameRate rate)
    : rate_(rate), frame_(std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(rate.frameDuration()))) {}

NullOutput::~NullOutput() = default;

std::string NullOutput::name() const {
  char buffer[64];
  std::snprintf(buffer, sizeof(buffer), "Relógio interno (%.4g fps)", rate_.fps());
  return buffer;
}

bool NullOutput::start() {
  deadline_ = Clock::now() + frame_;
  started_ = true;
  return true;
}

void NullOutput::stop() { started_ = false; }

bool NullOutput::present(ID3D11ShaderResourceView*, bool waitForClock) {
  if (lost_) return false;
  if (failNext_.exchange(false)) {
    lost_ = true;
    return false;
  }
  if (!started_) start();
  if (waitForClock) {
    const auto now = Clock::now();
    if (now > deadline_) {
      // Chegou tarde: os instantes que passaram contam como frames perdidos e o relógio retoma o passo, sem acumular atraso.
      const auto missed = (now - deadline_) / frame_ + 1;
      dropped_ += static_cast<std::uint64_t>(missed);
      deadline_ += frame_ * missed;
    }
    sleepUntil(deadline_);
    deadline_ += frame_;
  }
  delivered_++;
  return true;
}

}  // namespace smartcg
