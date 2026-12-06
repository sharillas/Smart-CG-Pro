#include <doctest/doctest.h>
#include <smartcg/core/pose.h>

#include "helpers.h"

using namespace smartcg;

TEST_CASE("pose: entrada sobe 86 px e aparece") {
  const Scene& s = *exampleScene();
  Pose p0 = poseOf(s, "nome", SegmentKind::In, 0.0);
  CHECK(p0.opacity == doctest::Approx(0.0)); CHECK(p0.offsetY == doctest::Approx(86.0));
  Pose p1 = poseOf(s, "nome", SegmentKind::In, 0.4);
  CHECK(p1.opacity == doctest::Approx(1.0)); CHECK(p1.offsetY == doctest::Approx(0.0));
  CHECK(poseOf(s, "nome", SegmentKind::Hold, 5.0).opacity == doctest::Approx(1.0));
  CHECK(poseOf(s, "nome", SegmentKind::Out, 0.4).opacity == doctest::Approx(0.0));
}

TEST_CASE("pose: a cena inteira e o nó combinam") {
  Scene s = parseScene(sceneWith(R"("nodes":[{"id":"a","kind":"rect"},{"id":"b","kind":"rect"}],"segments":{"in":{"duration":1,"tracks":[
    {"node":"*","property":"opacity","keys":[{"t":0,"v":0.5}]},{"node":"a","property":"opacity","keys":[{"t":0,"v":0.5}]},
    {"node":"*","property":"offsetX","keys":[{"t":0,"v":10}]},{"node":"a","property":"offsetX","keys":[{"t":0,"v":5}]},
    {"node":"*","property":"scale","keys":[{"t":0,"v":2}]},{"node":"a","property":"scale","keys":[{"t":0,"v":3}]}]}})"));
  Pose a = poseOf(s, "a", SegmentKind::In, 0.0);
  CHECK(a.opacity == doctest::Approx(0.25)); CHECK(a.offsetX == doctest::Approx(15)); CHECK(a.scale == doctest::Approx(6));
  Pose b = poseOf(s, "b", SegmentKind::In, 0.0);
  CHECK(b.opacity == doctest::Approx(0.5)); CHECK(b.offsetX == doctest::Approx(10)); CHECK(b.scale == doctest::Approx(2));
}

TEST_CASE("texto: o campo ganha ao texto do nó") {
  const Scene& s = *exampleScene();
  CHECK(textOf(s.nodes[2], {{"f0", "João Ferreira"}}) == "João Ferreira");
  CHECK(textOf(s.nodes[2], {}) == "Maria Antónia Lopes");
}
