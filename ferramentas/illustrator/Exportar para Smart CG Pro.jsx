// Exportar para Smart CG Pro — Adobe Illustrator (Ficheiro > Scripts > Outro script…)
//
// Exporta o documento aberto para uma cena do Smart CG Pro:
//   - a prancheta ativa dá a resolução da cena;
//   - cada camada de topo visível vira uma imagem (SVG com o texto em contornos, ou PNG a 1x ou 2x),
//     na posição que tem na prancheta;
//   - uma camada cujo nome comece por # vira um campo de texto: o primeiro texto que lá estiver dá o tipo
//     de letra, o tamanho, a cor e a posição, e o nome da camada (sem o #) fica o título do campo.
// A cena fica em <pasta de trabalho>\cenas\<id>\ com um scene.json e as imagens em assets\.
//
// Escrito em ES3 (é o que o ExtendScript entende): sem let/const, sem funções seta, sem JSON.
// Licença MIT. Autor: sharillas.

var SGP = (function () {
  var ACCENTS = {
    "á": "a", "à": "a", "â": "a", "ã": "a", "ä": "a", "é": "e", "è": "e", "ê": "e", "ë": "e",
    "í": "i", "ì": "i", "î": "i", "ï": "i", "ó": "o", "ò": "o", "ô": "o", "õ": "o", "ö": "o",
    "ú": "u", "ù": "u", "û": "u", "ü": "u", "ç": "c", "ñ": "n"
  };

  // Minúsculas, sem acentos, só letras, algarismos e hífenes — como os ids do Smart CG Pro.
  function slug(name, fallback) {
    var lower = String(name).toLowerCase();
    var out = "";
    for (var i = 0; i < lower.length; i++) {
      var c = lower.charAt(i);
      out += ACCENTS.hasOwnProperty(c) ? ACCENTS[c] : c;
    }
    out = out.replace(/[^a-z0-9]+/g, "-").replace(/^-+/, "").replace(/-+$/, "");
    return out === "" ? fallback : out;
  }

  // Um id que ainda não foi usado: base, base-2, base-3…
  function uniqueId(base, used) {
    var id = base;
    var n = 2;
    while (used.hasOwnProperty(id)) {
      id = base + "-" + n;
      n++;
    }
    used[id] = true;
    return id;
  }

  function hex2(n) {
    var v = Math.max(0, Math.min(255, Math.round(n)));
    var s = v.toString(16).toUpperCase();
    return s.length === 1 ? "0" + s : s;
  }

  function colorHex(r, g, b) {
    return "#" + hex2(r) + hex2(g) + hex2(b);
  }

  // 100 a 900, a partir do nome do estilo do tipo de letra ("Bold", "Light"…).
  function weightOf(style) {
    var s = String(style || "").toLowerCase();
    if (s.indexOf("black") >= 0 || s.indexOf("heavy") >= 0) return 900;
    if (s.indexOf("extrabold") >= 0 || s.indexOf("extra bold") >= 0 || s.indexOf("ultrabold") >= 0) return 800;
    if (s.indexOf("semibold") >= 0 || s.indexOf("semi bold") >= 0 || s.indexOf("demi") >= 0) return 600;
    if (s.indexOf("bold") >= 0) return 700;
    if (s.indexOf("medium") >= 0) return 500;
    if (s.indexOf("thin") >= 0 || s.indexOf("hairline") >= 0) return 100;
    if (s.indexOf("extralight") >= 0 || s.indexOf("ultralight") >= 0) return 200;
    if (s.indexOf("light") >= 0) return 300;
    return 400;
  }

  function round1(n) {
    return Math.round(n * 10) / 10;
  }

  // A caixa [esquerda, topo, direita, fundo] de um item, medida a partir do canto de cima à esquerda da
  // prancheta. O Illustrator tem o eixo y para cima ou para baixo conforme o sistema de coordenadas: vê-se
  // pela própria prancheta (topo menor que fundo = para baixo).
  function relativeBox(artboard, bounds) {
    var yDown = artboard[1] < artboard[3];
    var top = yDown ? bounds[1] - artboard[1] : artboard[1] - bounds[1];
    var bottom = yDown ? bounds[3] - artboard[1] : artboard[1] - bounds[3];
    return {
      x: round1(bounds[0] - artboard[0]),
      y: round1(top),
      width: round1(Math.abs(bounds[2] - bounds[0])),
      height: round1(Math.abs(bottom - top))
    };
  }

  // A parte de bounds que cai dentro da prancheta, ou null se não cair nenhuma.
  function clipToArtboard(artboard, bounds) {
    var yDown = artboard[1] < artboard[3];
    var topLimit = artboard[1];
    var bottomLimit = artboard[3];
    var top = yDown ? Math.max(bounds[1], topLimit) : Math.min(bounds[1], topLimit);
    var bottom = yDown ? Math.min(bounds[3], bottomLimit) : Math.max(bounds[3], bottomLimit);
    var left = Math.max(bounds[0], artboard[0]);
    var right = Math.min(bounds[2], artboard[2]);
    if (right <= left) return null;
    if (yDown ? bottom <= top : top <= bottom) return null;
    return [left, top, right, bottom];
  }

  function unionBounds(list) {
    var out = null;
    for (var i = 0; i < list.length; i++) {
      var b = list[i];
      if (out === null) {
        out = [b[0], b[1], b[2], b[3]];
        continue;
      }
      out[0] = Math.min(out[0], b[0]);
      out[2] = Math.max(out[2], b[2]);
      // topo e fundo: o "topo" é o que está mais longe do fundo, qualquer que seja o sentido do eixo
      var yDown = out[1] < out[3];
      out[1] = yDown ? Math.min(out[1], b[1]) : Math.max(out[1], b[1]);
      out[3] = yDown ? Math.max(out[3], b[3]) : Math.min(out[3], b[3]);
    }
    return out;
  }

  // O JSON escrito à mão: o ExtendScript não tem JSON.stringify.
  function quote(s) {
    var out = '"';
    for (var i = 0; i < s.length; i++) {
      var c = s.charAt(i);
      var code = s.charCodeAt(i);
      if (c === '"') out += '\\"';
      else if (c === "\\") out += "\\\\";
      else if (c === "\n") out += "\\n";
      else if (c === "\r") out += "\\r";
      else if (c === "\t") out += "\\t";
      else if (code < 32) out += "\\u" + ("0000" + code.toString(16)).slice(-4);
      else out += c;
    }
    return out + '"';
  }

  function toJson(value, indent) {
    var pad = indent || "";
    var next = pad + "  ";
    var i;
    if (value === null || value === undefined) return "null";
    if (typeof value === "string") return quote(value);
    if (typeof value === "number") return isFinite(value) ? String(value) : "0";
    if (typeof value === "boolean") return value ? "true" : "false";
    if (value instanceof Array) {
      if (value.length === 0) return "[]";
      var items = [];
      for (i = 0; i < value.length; i++) items.push(next + toJson(value[i], next));
      return "[\n" + items.join(",\n") + "\n" + pad + "]";
    }
    var parts = [];
    for (var key in value) {
      if (value.hasOwnProperty(key) && value[key] !== undefined) parts.push(next + quote(key) + ": " + toJson(value[key], next));
    }
    if (parts.length === 0) return "{}";
    return "{\n" + parts.join(",\n") + "\n" + pad + "}";
  }

  // model: { id, name, width, height, layers: [ { name, kind: "image"|"text", file, box, text } ] }
  //   image: box {x, y, width, height}, file "assets/x.svg"
  //   text:  text {contents, fontFamily, fontSize, fontWeight, color, align, x, y}
  // devolve a cena no formato do Smart CG Pro (docs\CENAS.md).
  function buildScene(model) {
    var fields = [];
    var nodes = [];
    var usedNodes = {};
    var usedFields = {};
    for (var i = 0; i < model.layers.length; i++) {
      var layer = model.layers[i];
      if (layer.kind === "text") {
        var title = String(layer.name).replace(/^#\s*/, "");
        var fieldId = uniqueId(slug(title, "campo"), usedFields);
        var t = layer.text;
        fields.push({ id: fieldId, title: title === "" ? fieldId : title, type: "text", "default": t.contents });
        var textNode = {
          id: uniqueId(slug(title, "texto"), usedNodes),
          kind: "text",
          name: title === "" ? fieldId : title,
          x: t.x,
          y: t.y,
          field: fieldId,
          text: t.contents,
          fontFamily: t.fontFamily,
          fontSize: t.fontSize,
          fontWeight: t.fontWeight,
          color: t.color
        };
        if (t.align === "center" || t.align === "right") textNode.align = t.align;
        nodes.push(textNode);
      } else {
        nodes.push({
          id: uniqueId(slug(layer.name, "imagem"), usedNodes),
          kind: "image",
          name: layer.name,
          x: layer.box.x,
          y: layer.box.y,
          width: layer.box.width,
          height: layer.box.height,
          file: layer.file
        });
      }
    }
    return {
      format: "smartcg.scene",
      version: 1,
      id: model.id,
      name: model.name,
      width: model.width,
      height: model.height,
      defaultLayer: 10,
      fields: fields,
      nodes: nodes,
      segments: {
        "in": { duration: 0.4, tracks: [{ node: "*", property: "opacity", keys: [{ t: 0, v: 0 }, { t: 0.4, v: 1, ease: "easeOut" }] }] },
        out: { duration: 0.4, tracks: [{ node: "*", property: "opacity", keys: [{ t: 0, v: 1 }, { t: 0.4, v: 0, ease: "easeIn" }] }] }
      }
    };
  }

  return {
    slug: slug,
    uniqueId: uniqueId,
    colorHex: colorHex,
    weightOf: weightOf,
    relativeBox: relativeBox,
    clipToArtboard: clipToArtboard,
    unionBounds: unionBounds,
    toJson: toJson,
    buildScene: buildScene
  };
})();

// ---------------------------------------------------------------------------------------------------------
// A parte que fala com o Illustrator. Só corre dentro dele (onde existe `app`).
// ---------------------------------------------------------------------------------------------------------

function sgpLayerBounds(layer) {
  var list = [];
  var items = layer.pageItems;
  for (var i = 0; i < items.length; i++) {
    var item = items[i];
    if (item.hidden) continue;
    list.push(item.visibleBounds);
  }
  return SGP.unionBounds(list);
}

function sgpTextOf(layer, artboard) {
  var frames = layer.textFrames;
  if (frames.length === 0) return null;
  var frame = frames[0];
  var attributes = frame.textRange.characterAttributes;
  var family = "Arial";
  var style = "";
  try {
    family = attributes.textFont.family;
    style = attributes.textFont.style;
  } catch (e) {}
  var color = "#FFFFFF";
  try {
    var fill = attributes.fillColor;
    if (fill.typename === "RGBColor") color = SGP.colorHex(fill.red, fill.green, fill.blue);
    else if (fill.typename === "GrayColor") color = SGP.colorHex(255 * (1 - fill.gray / 100), 255 * (1 - fill.gray / 100), 255 * (1 - fill.gray / 100));
    else color = "#000000";
  } catch (e2) {}
  var align = "left";
  try {
    var justification = String(frame.textRange.paragraphAttributes.justification);
    if (justification.indexOf("CENTER") >= 0) align = "center";
    else if (justification.indexOf("RIGHT") >= 0) align = "right";
  } catch (e3) {}
  var box = SGP.relativeBox(artboard, frame.visibleBounds);
  var anchorX = align === "center" ? box.x + box.width / 2 : align === "right" ? box.x + box.width : box.x;
  return {
    contents: String(frame.contents).replace(/\r/g, " "),
    fontFamily: family,
    fontSize: Math.round(attributes.size * 10) / 10,
    fontWeight: SGP.weightOf(style),
    color: color,
    align: align,
    x: Math.round(anchorX * 10) / 10,
    y: box.y
  };
}

function sgpAskFormat() {
  var dialog = new Window("dialog", "Exportar para Smart CG Pro");
  dialog.orientation = "column";
  dialog.alignChildren = "left";
  dialog.add("statictext", undefined, "Formato das imagens das camadas:");
  var svg = dialog.add("radiobutton", undefined, "SVG (vetorial, o texto passa a contornos) — recomendado");
  var png1 = dialog.add("radiobutton", undefined, "PNG à escala 1×");
  var png2 = dialog.add("radiobutton", undefined, "PNG à escala 2× (eventos em UHD)");
  svg.value = true;
  var buttons = dialog.add("group");
  buttons.add("button", undefined, "Exportar", { name: "ok" });
  buttons.add("button", undefined, "Cancelar", { name: "cancel" });
  if (dialog.show() !== 1) return null;
  if (png2.value) return { format: "png", scale: 2 };
  if (png1.value) return { format: "png", scale: 1 };
  return { format: "svg", scale: 1 };
}

function sgpExportLayer(doc, bounds, folder, name, choice) {
  var artboard = doc.artboards[doc.artboards.getActiveArtboardIndex()];
  var original = artboard.artboardRect;
  var file = new File(folder.fsName + "/" + name);
  try {
    artboard.artboardRect = bounds;
    if (choice.format === "svg") {
      var svg = new ExportOptionsSVG();
      svg.documentEncoding = SVGDocumentEncoding.UTF8;
      svg.coordinatePrecision = 3;
      svg.fontType = SVGFontType.OUTLINEFONT;
      svg.cssProperties = SVGCSSPropertyLocation.STYLEATTRIBUTES;
      svg.saveMultipleArtboards = false;
      doc.exportFile(file, ExportType.SVG, svg);
    } else {
      var png = new ExportOptionsPNG24();
      png.antiAliasing = true;
      png.transparency = true;
      png.artBoardClipping = true;
      png.horizontalScale = 100 * choice.scale;
      png.verticalScale = 100 * choice.scale;
      doc.exportFile(file, ExportType.PNG24, png);
    }
  } finally {
    artboard.artboardRect = original;
  }
}

function sgpMain() {
  if (app.documents.length === 0) {
    alert("Abre primeiro um documento do Illustrator.");
    return;
  }
  var doc = app.activeDocument;
  var artboardIndex = doc.artboards.getActiveArtboardIndex();
  var board = doc.artboards[artboardIndex];
  var artboard = board.artboardRect;
  var width = Math.round(Math.abs(artboard[2] - artboard[0]));
  var height = Math.round(Math.abs(artboard[3] - artboard[1]));
  if (width < 16 || height < 16) {
    alert("A prancheta é pequena de mais para uma cena (mínimo 16 × 16).");
    return;
  }

  var choice = sgpAskFormat();
  if (choice === null) return;

  var home = new Folder(Folder.myDocuments + "/Smart CG Pro");
  var workspace = Folder.selectDialog("Pasta de trabalho do Smart CG Pro", home.exists ? home : Folder.myDocuments);
  if (workspace === null) return;

  var baseName = doc.name.replace(/\.[^.]*$/, "");
  var sceneId = SGP.slug(baseName, "cena-illustrator");
  var sceneFolder = new Folder(workspace.fsName + "/cenas/" + sceneId);
  if (new File(sceneFolder.fsName + "/scene.json").exists && !confirm("A cena «" + sceneId + "» já existe. Substituir?")) return;
  var assets = new Folder(sceneFolder.fsName + "/assets");
  if (!assets.exists && !assets.create()) {
    alert("Não consegui criar a pasta " + assets.fsName);
    return;
  }

  // Esconder tudo, depois mostrar uma camada de cada vez para a exportar sozinha.
  var visibility = [];
  var i;
  for (i = 0; i < doc.layers.length; i++) visibility.push(doc.layers[i].visible);

  var layers = [];
  var skipped = [];
  var usedFiles = {};
  var originalRect = board.artboardRect;
  try {
    for (i = doc.layers.length - 1; i >= 0; i--) {
      var layer = doc.layers[i];
      if (!visibility[i]) continue;
      if (layer.name.charAt(0) === "#") {
        var text = sgpTextOf(layer, artboard);
        if (text === null) skipped.push(layer.name + " (não tem texto)");
        else layers.push({ name: layer.name, kind: "text", text: text });
        continue;
      }
      var bounds = sgpLayerBounds(layer);
      var clipped = bounds === null ? null : SGP.clipToArtboard(artboard, bounds);
      if (clipped === null) {
        skipped.push(layer.name + " (vazia ou fora da prancheta)");
        continue;
      }
      var j;
      for (j = 0; j < doc.layers.length; j++) doc.layers[j].visible = j === i;
      var base = SGP.uniqueId(SGP.slug(layer.name, "camada"), usedFiles);
      var fileName = base + (choice.format === "svg" ? ".svg" : ".png");
      sgpExportLayer(doc, clipped, assets, fileName, choice);
      layers.push({ name: layer.name, kind: "image", file: "assets/" + fileName, box: SGP.relativeBox(artboard, clipped) });
    }
  } finally {
    board.artboardRect = originalRect;
    for (i = 0; i < doc.layers.length; i++) doc.layers[i].visible = visibility[i];
  }

  if (layers.length === 0) {
    alert("Não havia nada para exportar: precisas de pelo menos uma camada visível com conteúdo.");
    return;
  }

  var scene = SGP.buildScene({ id: sceneId, name: baseName, width: width, height: height, layers: layers });
  var sceneFile = new File(sceneFolder.fsName + "/scene.json");
  sceneFile.encoding = "UTF-8";
  if (!sceneFile.open("w")) {
    alert("Não consegui escrever " + sceneFile.fsName);
    return;
  }
  sceneFile.write(SGP.toJson(scene) + "\n");
  sceneFile.close();

  var message = "Cena «" + sceneId + "» exportada para\n" + sceneFolder.fsName + "\n\nAbre-a no Editor do Smart CG Pro.";
  if (skipped.length > 0) message += "\n\nSaltadas:\n- " + skipped.join("\n- ");
  alert(message);
}

if (typeof app !== "undefined") {
  sgpMain();
} else if (typeof module !== "undefined") {
  module.exports = SGP;
}
