// O ExtendScript do Illustrator só entende ES3: este teste recusa a sintaxe e as funções mais novas.
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");

test("o script não usa nada que o ExtendScript não entenda", () => {
  const source = fs.readFileSync(path.join(__dirname, "..", "Exportar para Smart CG Pro.jsx"), "utf8");
  const code = source.split("\n").filter((line) => !/^\s*\/\//.test(line)).join("\n");
  const banned = [/\blet\b/, /\bconst\b/, /=>/, /\.forEach\(/, /\.map\(/, /\.filter\(/, /\.reduce\(/, /\.trim\(/, /\bJSON\./, /Array\.isArray/, /Object\.keys/, /`/, /,\s*[}\]]/];
  for (const pattern of banned) assert.ok(!pattern.test(code), `usa ${pattern}`);
});
