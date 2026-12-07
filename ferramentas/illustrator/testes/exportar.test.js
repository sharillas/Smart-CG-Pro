// Testes do núcleo do script do Illustrator: nomes, medidas e o JSON que escreve.
// Correm com `node --test ferramentas/illustrator/testes`.
const test = require("node:test");
const assert = require("node:assert/strict");
const path = require("node:path");
const SGP = require(path.join(__dirname, "..", "Exportar para Smart CG Pro.jsx"));

test("slug tira acentos e deixa só letras, algarismos e hífenes", () => {
  assert.equal(SGP.slug("Rodapé Última Hora!"), "rodape-ultima-hora");
  assert.equal(SGP.slug("  --Logo__2--  "), "logo-2");
  assert.equal(SGP.slug("#Nome", "x"), "nome");
  assert.equal(SGP.slug("???", "camada"), "camada");
});

test("uniqueId acrescenta -2, -3 aos repetidos", () => {
  const used = {};
  assert.equal(SGP.uniqueId("logo", used), "logo");
  assert.equal(SGP.uniqueId("logo", used), "logo-2");
  assert.equal(SGP.uniqueId("logo", used), "logo-3");
});

test("colorHex arredonda e limita a 0..255", () => {
  assert.equal(SGP.colorHex(18, 53, 91), "#12355B");
  assert.equal(SGP.colorHex(255.4, -3, 300), "#FF00FF");
});

test("weightOf lê o estilo do tipo de letra", () => {
  assert.equal(SGP.weightOf("Bold"), 700);
  assert.equal(SGP.weightOf("Regular"), 400);
  assert.equal(SGP.weightOf("Black"), 900);
  assert.equal(SGP.weightOf("Semibold"), 600);
  assert.equal(SGP.weightOf("Extra Bold"), 800);
  assert.equal(SGP.weightOf("Light"), 300);
  assert.equal(SGP.weightOf(undefined), 400);
});

test("relativeBox serve com o eixo y para baixo e para cima", () => {
  // eixo y para baixo: prancheta 0,0 → 1920,1080
  assert.deepEqual(SGP.relativeBox([0, 0, 1920, 1080], [100, 800, 500, 1000]), { x: 100, y: 800, width: 400, height: 200 });
  // eixo y para cima: o topo da prancheta é o maior y
  assert.deepEqual(SGP.relativeBox([0, 1080, 1920, 0], [100, 280, 500, 80]), { x: 100, y: 800, width: 400, height: 200 });
  // prancheta que não começa na origem
  assert.deepEqual(SGP.relativeBox([-500, -200, 1420, 880], [-400, 600, 0, 700]), { x: 100, y: 800, width: 400, height: 100 });
});

test("clipToArtboard corta o que sai da prancheta e recusa o que está fora", () => {
  assert.deepEqual(SGP.clipToArtboard([0, 0, 1920, 1080], [-50, 900, 400, 1200]), [0, 900, 400, 1080]);
  assert.equal(SGP.clipToArtboard([0, 0, 1920, 1080], [2000, 0, 2100, 100]), null);
  assert.equal(SGP.clipToArtboard([0, 0, 1920, 1080], [0, 1100, 100, 1200]), null);
  // y para cima
  assert.deepEqual(SGP.clipToArtboard([0, 1080, 1920, 0], [10, 1200, 400, 900]), [10, 1080, 400, 900]);
});

test("unionBounds junta as caixas nos dois sentidos do eixo", () => {
  assert.deepEqual(SGP.unionBounds([[10, 10, 50, 50], [30, 5, 90, 40]]), [10, 5, 90, 50]);
  assert.deepEqual(SGP.unionBounds([[10, 50, 50, 10], [30, 60, 90, 40]]), [10, 60, 90, 10]);
  assert.equal(SGP.unionBounds([]), null);
});

const model = {
  id: "rodape",
  name: "Rodapé",
  width: 1920,
  height: 1080,
  layers: [
    { name: "Fundo", kind: "image", file: "assets/fundo.svg", box: { x: 100, y: 800, width: 900, height: 200 } },
    { name: "#Nome do orador", kind: "text", text: { contents: "Maria Lopes", fontFamily: "Arial", fontSize: 64, fontWeight: 700, color: "#FFFFFF", align: "left", x: 150, y: 830 } },
    { name: "#Cargo", kind: "text", text: { contents: "Diretora", fontFamily: "Arial", fontSize: 36, fontWeight: 400, color: "#3FC1F2", align: "center", x: 550, y: 920 } },
    { name: "Fundo", kind: "image", file: "assets/fundo-2.svg", box: { x: 0, y: 0, width: 10, height: 10 } }
  ]
};

test("buildScene escreve a cena no formato do Smart CG Pro", () => {
  const scene = SGP.buildScene(model);
  assert.equal(scene.format, "smartcg.scene");
  assert.equal(scene.version, 1);
  assert.equal(scene.id, "rodape");
  assert.equal(scene.width, 1920);
  assert.deepEqual(scene.fields, [
    { id: "nome-do-orador", title: "Nome do orador", type: "text", default: "Maria Lopes" },
    { id: "cargo", title: "Cargo", type: "text", default: "Diretora" }
  ]);
  assert.deepEqual(scene.nodes.map((n) => n.id), ["fundo", "nome-do-orador", "cargo", "fundo-2"]);
  assert.deepEqual(scene.nodes[0], { id: "fundo", kind: "image", name: "Fundo", x: 100, y: 800, width: 900, height: 200, file: "assets/fundo.svg" });
  const name = scene.nodes[1];
  assert.equal(name.field, "nome-do-orador");
  assert.equal(name.text, "Maria Lopes");
  assert.equal(name.fontSize, 64);
  assert.equal(name.fontWeight, 700);
  assert.equal(name.align, undefined);          // à esquerda é o normal: não se escreve
  assert.equal(scene.nodes[2].align, "center");
  assert.equal(scene.segments["in"].tracks[0].node, "*");
});

test("toJson escreve JSON válido que volta igual, com acentos e aspas", () => {
  const scene = SGP.buildScene({
    id: "x", name: 'Cena "com" aspas\\ e acentos: ção', width: 1920, height: 1080,
    layers: [{ name: "#Título", kind: "text", text: { contents: "linha\n2\ttab", fontFamily: "Arial", fontSize: 12.5, fontWeight: 400, color: "#000000", align: "left", x: 0, y: 0 } }]
  });
  const text = SGP.toJson(scene);
  assert.deepEqual(JSON.parse(text), JSON.parse(JSON.stringify(scene)));
  assert.equal(JSON.parse(text).name, 'Cena "com" aspas\\ e acentos: ção');
  assert.equal(JSON.parse(text).nodes[0].text, "linha\n2\ttab");
});
