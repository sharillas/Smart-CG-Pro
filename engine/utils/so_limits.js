// [Smart Overlay] Limites e formatos do motor num só sítio.

// Camadas da saída web (1 = mais atrás). O SPX-GC original tinha 5.
const MAX_LAYERS = 20;

const PRESETS = {
  HD: { width: 1920, height: 1080 },
  '4K': { width: 3840, height: 2160 },
};
const MIN_SIDE = 16;
const MAX_SIDE = 16384;

// Lê a resolução da configuração: 'HD', '4K', 'AUTO' ou 'LARGURAxALTURA'
// (ex.: '3840x1080' para uma LED wall). Devolve null se não for nenhuma destas.
// Em AUTO a saída ocupa a janela toda e não há tamanho fixo.
function parseResolution(value) {
  const text = String(value == null ? '' : value).trim().toUpperCase();
  if (text === 'AUTO') return { mode: 'AUTO', width: null, height: null };
  if (PRESETS[text]) return { mode: text, ...PRESETS[text] };

  const match = /^(\d+)\s*X\s*(\d+)$/.exec(text);
  if (!match) return null;
  const width = Number(match[1]);
  const height = Number(match[2]);
  const valid = (side) => side >= MIN_SIDE && side <= MAX_SIDE;
  if (!valid(width) || !valid(height)) return null;

  const preset = Object.keys(PRESETS).find((k) => PRESETS[k].width === width && PRESETS[k].height === height);
  return { mode: preset || `${width}x${height}`, width, height };
}

module.exports = { MAX_LAYERS, MIN_SIDE, MAX_SIDE, parseResolution };
