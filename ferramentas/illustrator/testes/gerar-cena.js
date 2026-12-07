// Escreve numa pasta de trabalho a cena que o script do Illustrator escreveria para um documento de
// exemplo (duas camadas e um campo), com os SVG que o Illustrator exportaria. Serve ao teste de ponta a
// ponta, que depois põe o motor a ler e a desenhar o resultado.
// Uso: node gerar-cena.js <pasta de trabalho>
const fs = require("node:fs");
const path = require("node:path");
const SGP = require(path.join(__dirname, "..", "Exportar para Smart CG Pro.jsx"));

const workspace = process.argv[2];
if (!workspace) {
  console.error("falta a pasta de trabalho");
  process.exit(2);
}
const folder = path.join(workspace, "cenas", "ilustrador");
fs.mkdirSync(path.join(folder, "assets"), { recursive: true });

// 400x200 de um quadrado azul-escuro; 100x100 de um círculo vermelho (com a classe num <style>, como o
// Illustrator grava por omissão).
fs.writeFileSync(path.join(folder, "assets", "fundo.svg"),
  '<?xml version="1.0" encoding="UTF-8"?><svg xmlns="http://www.w3.org/2000/svg" width="400" height="200" viewBox="0 0 400 200">' +
  '<defs><style>.st0{fill:#12355B;}</style></defs><rect class="st0" width="400" height="200"/></svg>');
fs.writeFileSync(path.join(folder, "assets", "bola.svg"),
  '<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" viewBox="0 0 100 100"><circle cx="50" cy="50" r="50" fill="#C4302B"/></svg>');

const scene = SGP.buildScene({
  id: "ilustrador",
  name: "Do Illustrator",
  width: 1920,
  height: 1080,
  layers: [
    { name: "Fundo", kind: "image", file: "assets/fundo.svg", box: { x: 100, y: 800, width: 400, height: 200 } },
    { name: "Bola", kind: "image", file: "assets/bola.svg", box: { x: 600, y: 850, width: 100, height: 100 } },
    { name: "#Nome", kind: "text", text: { contents: "Maria Lopes", fontFamily: "Arial", fontSize: 48, fontWeight: 700, color: "#FFFFFF", align: "left", x: 120, y: 830 } }
  ]
});
fs.writeFileSync(path.join(folder, "scene.json"), SGP.toJson(scene) + "\n", "utf8");
