#include <doctest/doctest.h>
#include <smartcg/core/commands.h>
#include <smartcg/core/pose.h>

#include "alloc_counter.h"
#include "helpers.h"

using namespace smartcg;

TEST_CASE("o contador vê as alocações deste fio") {
  AllocScope scope;
  auto* p = new int(7);
  CHECK(scope.count() == 1);
  delete p;
}

TEST_CASE("frames estáveis não alocam") {
  LayerStack stack; stack.take(10, exampleScene(), {{"f0", "A"}}); stack.take(12, exampleScene(), {});
  CommandQueue q; std::vector<Command> scratch; scratch.reserve(1024);
  AllocScope scope;
  for (int frame = 0; frame < 100; frame++) {
    q.drainInto(scratch); stack.advance(0.02);
    for (const auto& slot : stack.slots()) if (slot.scene) (void)poseOf(*slot.scene, "nome", SegmentKind::Hold, slot.t);
  }
  CHECK(scope.count() == 0);
}
