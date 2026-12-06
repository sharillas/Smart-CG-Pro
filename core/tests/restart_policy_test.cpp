#include <doctest/doctest.h>
#include <smartcg/core/restart_policy.h>

using namespace smartcg;

TEST_CASE("relançamento") {
  RestartPolicy policy;
  CHECK(policy.onExit(0, 0) == RestartPolicy::Decision::Stop);
  CHECK(policy.onExit(kExitConfig, 0) == RestartPolicy::Decision::Stop);
  for (int i = 0; i < 5; i++) CHECK(policy.onExit(1, i) == RestartPolicy::Decision::Restart);
  CHECK(policy.onExit(1, 6) == RestartPolicy::Decision::GiveUp);
  RestartPolicy spaced; for (int i = 0; i < 10; i++) CHECK(spaced.onExit(1, i * 61.0) == RestartPolicy::Decision::Restart);
}

TEST_CASE("depois de a janela passar, volta a relançar") {
  RestartPolicy policy(2, 10);
  CHECK(policy.onExit(3, 0) == RestartPolicy::Decision::Restart);
  CHECK(policy.onExit(3, 1) == RestartPolicy::Decision::Restart);
  CHECK(policy.onExit(3, 2) == RestartPolicy::Decision::GiveUp);
  CHECK(policy.onExit(3, 30) == RestartPolicy::Decision::Restart);
}
