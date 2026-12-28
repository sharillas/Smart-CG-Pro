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

TEST_CASE("pose: os recortes vão de 0 a 1 e fica o maior entre a cena e o nó") {
  Scene s = parseScene(sceneWith(R"("nodes":[{"id":"a","kind":"rect"},{"id":"b","kind":"rect"}],"segments":{"in":{"duration":1,"tracks":[
    {"node":"a","property":"clipRight","keys":[{"t":0,"v":1},{"t":1,"v":0}]},
    {"node":"*","property":"clipRight","keys":[{"t":0,"v":0.25}]},
    {"node":"a","property":"clipLeft","keys":[{"t":0,"v":2}]},
    {"node":"a","property":"clipTop","keys":[{"t":0,"v":-1}]},
    {"node":"b","property":"clipBottom","keys":[{"t":0,"v":0.4}]}]}})"));
  const Pose start = poseOf(s, "a", SegmentKind::In, 0.0);
  CHECK(start.clipRight == doctest::Approx(1.0)); CHECK(start.clipLeft == doctest::Approx(1.0)); CHECK(start.clipTop == doctest::Approx(0.0));
  const Pose half = poseOf(s, "a", SegmentKind::In, 0.5);
  CHECK(half.clipRight == doctest::Approx(0.5));
  CHECK(poseOf(s, "a", SegmentKind::In, 1.0).clipRight == doctest::Approx(0.25));   // a da cena inteira fica
  const Pose b = poseOf(s, "b", SegmentKind::In, 0.0);
  CHECK(b.clipRight == doctest::Approx(0.25)); CHECK(b.clipBottom == doctest::Approx(0.4)); CHECK(b.clipLeft == doctest::Approx(0.0));
  const Pose hold = poseOf(s, "a", SegmentKind::Hold, 0.0);
  CHECK(hold.clipLeft == 0.0); CHECK(hold.clipRight == 0.0); CHECK(hold.clipTop == 0.0); CHECK(hold.clipBottom == 0.0);
}

TEST_CASE("pose: o ciclo repete-se enquanto o grafismo está no ar e combina com a entrada") {
  const Scene s = parseScene(sceneWith(R"("nodes":[{"id":"a","kind":"rect"},{"id":"b","kind":"rect"}],"segments":{
    "in":{"duration":1,"tracks":[{"node":"a","property":"opacity","keys":[{"t":0,"v":0},{"t":1,"v":1}]}]},
    "loop":{"duration":10,"tracks":[
      {"node":"a","property":"offsetX","keys":[{"t":0,"v":0},{"t":10,"v":-100}]},
      {"node":"b","property":"opacity","keys":[{"t":0,"v":1},{"t":4,"v":0},{"t":10,"v":1}]}]}})"));
  // Sem relógio (a versão de quatro argumentos) o ciclo não conta: é só a entrada e a saída.
  CHECK(poseOf(s, "a", SegmentKind::Hold, 3.0).offsetX == doctest::Approx(0));
  // Com o relógio da camada o ciclo corre, em qualquer estado.
  CHECK(poseOf(s, "a", SegmentKind::Hold, 3.0, 5.0).offsetX == doctest::Approx(-50));
  CHECK(poseOf(s, "a", SegmentKind::Hold, 0.0, 12.5).offsetX == doctest::Approx(-25));  // recomeça de 10 em 10 s
  CHECK(poseOf(s, "a", SegmentKind::Out, 0.0, 5.0).offsetX == doctest::Approx(-50));    // e continua durante a saída
  // Durante a entrada, o ciclo e a entrada multiplicam e somam como as outras animações.
  const Pose both = poseOf(s, "a", SegmentKind::In, 0.5, 2.0);
  CHECK(both.opacity == doctest::Approx(0.5)); CHECK(both.offsetX == doctest::Approx(-20));
  CHECK(poseOf(s, "b", SegmentKind::Hold, 0.0, 4.0).opacity == doctest::Approx(0));
  CHECK(poseOf(s, "b", SegmentKind::Hold, 0.0, 14.0).opacity == doctest::Approx(0));    // a mesma fase, um ciclo depois
  CHECK(poseOf(s, "b", SegmentKind::Hold, 0.0, 0.0).opacity == doctest::Approx(1));
  // Uma cena sem ciclo não muda com o relógio.
  CHECK(poseOf(*exampleScene(), "nome", SegmentKind::Hold, 5.0, 99.0).opacity == doctest::Approx(1.0));
}

TEST_CASE("texto que corre: o deslocamento anda à velocidade pedida e dá a volta ao ciclo") {
  Node node;
  node.kind = NodeKind::Text;
  node.maxWidth = 1000;
  node.marquee = 100;
  // O ciclo é o maior entre o texto e a janela, mais a folga entre cópias.
  CHECK(marqueeCycle(node, 3000) == doctest::Approx(3000 + kMarqueeGap));
  CHECK(marqueeCycle(node, 200) == doctest::Approx(1000 + kMarqueeGap));
  CHECK(marqueeShift(node, 3000, 0) == doctest::Approx(0));
  CHECK(marqueeShift(node, 3000, 2.5) == doctest::Approx(-250));
  CHECK(marqueeShift(node, 3000, (3000 + kMarqueeGap) / 100.0) == doctest::Approx(0).epsilon(1e-9));  // uma volta inteira
  CHECK(marqueeShift(node, 3000, (3000 + kMarqueeGap) / 100.0 + 1) == doctest::Approx(-100));
  node.marquee = 0;
  CHECK(marqueeShift(node, 3000, 50) == 0);  // parado
}
