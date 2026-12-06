// [Smart Overlay] O que está no ar em cada camada da saída web.
//
// Tudo o que vai para os renderers passa por io.emit('SPXMessage2Client', ...),
// venha do controlador, da API ou de um plugin. Escutando esse ponto único
// sabe-se sempre o estado das camadas sem mexer no código de playout.

const { MAX_LAYERS } = require('./so_limits.js');

const layers = new Map();

function layerNumber(value) {
  const number = parseInt(value, 10);
  if (!(number >= 1)) return null;
  return Math.min(number, MAX_LAYERS); // o renderer faz o mesmo corte
}

// O motor envia os campos como [{ f0: 'a' }, { f1: 'b' }]; a API usa { f0: 'a', f1: 'b' }.
function fieldsToObject(fields) {
  const result = {};
  if (!Array.isArray(fields)) return result;
  for (const entry of fields) {
    if (!entry || typeof entry !== 'object') continue;
    if ('field' in entry) {
      result[entry.field] = entry.value == null ? '' : String(entry.value);
    } else {
      for (const key of Object.keys(entry)) result[key] = entry[key] == null ? '' : String(entry[key]);
    }
  }
  return result;
}

function track(data) {
  if (!data || typeof data !== 'object') return;
  if (data.playmode === 'preview') return; // a pré-visualização não é emissão

  if (data.spxcmd === 'clearAllLayers') return layers.clear();

  const layer = layerNumber(data.spxcmd === 'clearLayer' ? data.layerno : data.webplayout);
  if (!layer) return;

  if (data.spxcmd === 'playTemplate') {
    const fields = fieldsToObject(data.fields);
    const itemId = fields.epochID || null;
    delete fields.epochID;
    layers.set(layer, {
      layer,
      relpath: data.relpath || '',
      itemId,
      fields,
      since: new Date().toISOString(),
    });
  } else if (data.spxcmd === 'updateTemplate') {
    const current = layers.get(layer);
    if (!current) return;
    const fields = fieldsToObject(data.fields);
    delete fields.epochID;
    Object.assign(current.fields, fields);
  } else if (data.spxcmd === 'stopTemplate' || data.spxcmd === 'clearLayer') {
    layers.delete(layer);
  }
}

function snapshot() {
  return [...layers.values()].sort((a, b) => a.layer - b.layer);
}

function reset() {
  layers.clear();
}

// Liga o registo ao socket.io do motor.
function attach(io) {
  const emit = io.emit.bind(io);
  io.emit = function (event, data, ...rest) {
    if (event === 'SPXMessage2Client') {
      try {
        track(data);
      } catch (error) {
        // o registo de estado nunca pode impedir um grafismo de ir para o ar
      }
    }
    return emit(event, data, ...rest);
  };
}

module.exports = { attach, track, snapshot, reset, fieldsToObject };
