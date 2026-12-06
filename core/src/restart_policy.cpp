#include <smartcg/core/restart_policy.h>

#include <algorithm>

namespace smartcg {

RestartPolicy::RestartPolicy(int maxRestarts, double windowSeconds) : maxRestarts_(maxRestarts), window_(windowSeconds) {}

RestartPolicy::Decision RestartPolicy::onExit(int exitCode, double nowSeconds) {
  if (exitCode == kExitOk || exitCode == kExitConfig) return Decision::Stop;
  std::erase_if(restarts_, [&](double when) { return nowSeconds - when >= window_; });
  if (static_cast<int>(restarts_.size()) >= maxRestarts_) return Decision::GiveUp;
  restarts_.push_back(nowSeconds);
  return Decision::Restart;
}

}  // namespace smartcg
