// ===============================================================
// Smart Overlay — API própria do motor, montada em /so/ no server.js.
//
// É por aqui que programas externos (Bitfocus Companion, Stream Deck,
// automação) e a própria aplicação falam com o motor. A documentação
// está em docs/API.md e, com o motor a correr, em GET /so/api.
//
// Tudo o que acrescentamos ao motor entra por este ficheiro e pelos
// utils/so_*.js, para ser fácil de separar do código original do SPX-GC.
// ===============================================================

const express = require('express');
const fs = require('fs');
const path = require('path');
const router = express.Router();
const logger = require('../utils/logger');
const spx = require('../utils/spx_server_functions.js');
const PlayoutWEB = require('../utils/playout_webplayer.js');
const PlayoutCCG = require('../utils/playout_casparCG.js');
const layerState = require('../utils/so_state.js');
const { MAX_LAYERS, parseResolution } = require('../utils/so_limits.js');

// Se a app for fechada à força (ex.: Gestor de Tarefas) o canal com ela cai;
// o motor sai sozinho em vez de ficar órfão a segurar a porta.
if (process.channel) {
  process.on('disconnect', function () { process.exit(0); });
}

const ENDPOINTS = [
  ['GET', '/so/api', 'Esta lista.'],
  ['GET', '/so/api/state', 'Versão, resolução e o que está no ar em cada camada.'],
  ['GET', '/so/api/projects', 'Projetos e respetivos rundowns.'],
  ['GET', '/so/api/projects/:project/rundowns/:rundown', 'Itens de um rundown, com campos e estado.'],
  ['POST', '/so/api/projects/:project/rundowns/:rundown/items/:id/:command', 'play, stop ou continue num item do rundown.'],
  ['POST', '/so/api/projects/:project/templates', 'Adiciona (ou atualiza) um template no projeto. Corpo: { relpath }.'],
  ['POST', '/so/api/playout', 'Põe um template diretamente no ar. Corpo: { command, relpath, layer, fields }.'],
  ['POST', '/so/api/controller/:command', 'Comanda o controlador aberto: play, stop, continue, next, previous, first, last, stop-all.'],
  ['POST', '/so/api/clear', 'Limpa todas as camadas (pânico).'],
  ['GET', '/so/api/resolution', 'Resolução da saída.'],
  ['POST', '/so/api/resolution', 'Muda a resolução. Corpo: { resolution: "HD" | "4K" | "AUTO" | "3840x1080" }.'],
];

const PLAYOUT_COMMANDS = { play: 'playTemplate', stop: 'stopTemplate', update: 'updateTemplate', next: 'nextTemplate' };
const ITEM_COMMANDS = { play: 'play', stop: 'stop', continue: 'next' };
const CONTROLLER_COMMANDS = {
  play: 'ItemPlay',
  stop: 'ItemStop',
  continue: 'ItemContinue',
  next: 'RundownFocusNext',
  previous: 'RundownFocusPrevious',
  first: 'RundownFocusFirst',
  last: 'RundownFocusLast',
  'stop-all': 'RundownStopAll',
};

function fail(res, status, message) {
  return res.status(status).json({ error: message });
}

// Nomes de projeto e de rundown vêm no endereço: nunca podem sair da pasta de dados.
function safeName(value) {
  const name = String(value || '');
  if (!name || name.startsWith('.') || /[\\/:*?"<>|]/.test(name) || name.includes('..')) return null;
  return name;
}

function countClients(clientName) {
  let count = 0;
  for (const socket of global.io.sockets.sockets.values()) {
    if (socket.SPXClientName === clientName) count++;
  }
  return count;
}

function projectDir(project) {
  const dir = path.join(spx.getDatarootFolder(), project);
  return fs.existsSync(dir) && fs.statSync(dir).isDirectory() ? dir : null;
}

function rundownNames(dir) {
  const dataDir = path.join(dir, 'data');
  if (!fs.existsSync(dataDir)) return [];
  return fs.readdirSync(dataDir)
    .filter((file) => file.toLowerCase().endsWith('.json'))
    .map((file) => file.slice(0, -5))
    .sort();
}

function describeItem(item) {
  return {
    id: item.itemID,
    description: item.description || '',
    relpath: item.relpath || '',
    layer: item.webplayout === '-' ? null : parseInt(item.webplayout, 10),
    out: item.out || 'manual',
    onAir: String(item.onair) === 'true',
    fields: (item.DataFields || [])
      .filter((field) => field.field)
      .map((field) => ({ field: field.field, title: field.title || '', type: field.ftype || '', value: field.value == null ? '' : field.value })),
  };
}

// Corre um handler interno do motor (feito para req/res do Express) como uma função normal.
function callHandler(handler, body) {
  return new Promise((resolve) => {
    const res = {
      statusCode: 200,
      status(code) { this.statusCode = code; return this; },
      send(payload) { resolve({ status: this.statusCode, body: payload }); return this; },
      json(payload) { resolve({ status: this.statusCode, body: payload }); return this; },
      redirect(url) { resolve({ status: 302, body: url }); return this; },
    };
    Promise.resolve(handler({ body, query: {}, params: {}, session: { user: 'api' } }, res))
      .catch((error) => resolve({ status: 500, body: String(error) }));
  });
}

// ------------------------------------------------------------- acesso

// Com uma apikey na configuração, todos os pedidos têm de a trazer:
// cabeçalho "x-api-key", ou "apikey" no endereço ou no corpo.
router.use('/api', function (req, res, next) {
  const expected = config.general.apikey;
  if (!expected) return next();
  const given = req.get('x-api-key') || req.query.apikey || (req.body && req.body.apikey);
  if (given === expected) return next();
  return fail(res, 401, 'apikey em falta ou errada');
});

// ------------------------------------------------------------- leitura

router.get('/api', function (req, res) {
  res.json({
    name: 'Smart Overlay',
    version: global.vers,
    endpoints: ENDPOINTS.map(([method, route, description]) => ({ method, path: route, description })),
  });
});

router.get('/api/state', function (req, res) {
  const resolution = parseResolution(config.general.resolution) || parseResolution('HD');
  res.json({
    name: 'Smart Overlay',
    version: global.vers,
    resolution,
    maxLayers: MAX_LAYERS,
    renderers: countClients('SPX_RENDERER'),
    controllers: countClients('SPX_CONTROLLER'),
    layers: layerState.snapshot(),
  });
});

router.get('/api/projects', function (req, res) {
  const root = spx.getDatarootFolder();
  const projects = fs.readdirSync(root, { withFileTypes: true })
    .filter((entry) => entry.isDirectory() && !entry.name.startsWith('.'))
    .map((entry) => ({ name: entry.name, rundowns: rundownNames(path.join(root, entry.name)) }))
    .sort((a, b) => a.name.localeCompare(b.name));
  res.json({ projects });
});

function loadRundown(req, res) {
  const project = safeName(req.params.project);
  const rundown = safeName(req.params.rundown);
  if (!project || !rundown) return fail(res, 400, 'nome de projeto ou de rundown inválido') && null;
  const dir = projectDir(project);
  if (!dir) return fail(res, 404, 'projeto não encontrado: ' + project) && null;
  const file = path.join(dir, 'data', rundown + '.json');
  if (!fs.existsSync(file)) return fail(res, 404, 'rundown não encontrado: ' + rundown) && null;
  const data = spx.GetJsonData(file);
  return { project, rundown, file, items: Array.isArray(data.templates) ? data.templates : [] };
}

router.get('/api/projects/:project/rundowns/:rundown', function (req, res) {
  const found = loadRundown(req, res);
  if (!found) return;
  res.json({ project: found.project, rundown: found.rundown, items: found.items.map(describeItem) });
});

router.get('/api/resolution', function (req, res) {
  res.json(parseResolution(config.general.resolution) || parseResolution('HD'));
});

// ------------------------------------------------------------- playout

router.post('/api/projects/:project/rundowns/:rundown/items/:id/:command', async function (req, res) {
  const command = ITEM_COMMANDS[req.params.command];
  if (!command) return fail(res, 400, 'comando tem de ser play, stop ou continue');
  const found = loadRundown(req, res);
  if (!found) return;
  const id = String(req.params.id);
  if (!found.items.some((item) => String(item.itemID) === id)) {
    return fail(res, 404, 'item não encontrado no rundown: ' + id);
  }

  // O mesmo caminho que o botão do controlador usa, a ler o rundown do disco
  // e a avisar o controlador para acender/apagar o item.
  const gcPlayout = require('./routes-application.js').gcPlayout;
  const result = await callHandler(gcPlayout, {
    command,
    datafile: found.file,
    epoch: id,
    forceFileReadOnce: true,
    updateRundownItem: { updateUI: true, itemID: id },
  });
  if (result.status !== 200) return fail(res, 500, String(result.body || 'erro no playout'));
  res.json({ ok: true, command: req.params.command, item: id });
});

router.post('/api/playout', function (req, res) {
  const spxcmd = PLAYOUT_COMMANDS[req.body && req.body.command];
  const relpath = String((req.body && req.body.relpath) || '');
  const layer = parseInt(req.body && req.body.layer, 10);
  const fields = Array.isArray(req.body && req.body.fields) ? req.body.fields : [];

  if (!spxcmd) return fail(res, 400, 'command tem de ser play, stop, update ou next');
  if (!(layer >= 1 && layer <= MAX_LAYERS)) return fail(res, 400, 'layer tem de estar entre 1 e ' + MAX_LAYERS);
  if (!relpath.startsWith('/') || relpath.includes('..')) return fail(res, 400, 'relpath inválido');

  logger.verbose('Smart Overlay playout: ' + spxcmd + ' ' + relpath + ' (layer ' + layer + ')');
  PlayoutWEB.webPlayoutController({
    spxcmd: spxcmd,
    projectFormat: 'SPX',
    webplayout: String(layer),
    relpath: relpath,
    fields: fields.map((f) => ({ field: String(f.field), value: String(f.value == null ? '' : f.value) })),
  });
  res.json({ ok: true });
});

router.post('/api/controller/:command', function (req, res) {
  const APIcmd = CONTROLLER_COMMANDS[req.params.command];
  if (!APIcmd) return fail(res, 400, 'comando desconhecido: ' + req.params.command);
  const controllers = countClients('SPX_CONTROLLER');
  if (controllers === 0) return fail(res, 409, 'não há nenhum controlador aberto para receber o comando');
  global.io.emit('SPXMessage2Controller', { APIcmd });
  res.json({ ok: true, command: req.params.command, controllers });
});

router.post('/api/clear', function (req, res) {
  global.io.emit('SPXMessage2Client', { spxcmd: 'clearAllLayers' });
  global.io.emit('SPXMessage2Controller', { APIcmd: 'RundownAllStatesToStopped' });
  if (spx.CCGServersConfigured) PlayoutCCG.clearChannelsFromGCServer();
  res.json({ ok: true });
});

// ------------------------------------------------------------- configuração

router.post('/api/resolution', async function (req, res) {
  const size = parseResolution(req.body && req.body.resolution);
  if (!size) return fail(res, 400, 'resolução inválida: usa HD, 4K, AUTO ou LARGURAxALTURA (ex.: 3840x1080)');
  config.general.resolution = size.mode;
  await spx.writeFile(global.configfileref, config);
  logger.info('Smart Overlay: resolução da saída mudou para ' + size.mode);
  res.json(size);
});

// Adiciona um template a um projeto, ou atualiza a definição se já lá estiver.
// Os itens que já existem nos rundowns guardam a sua própria cópia dos campos
// e não são alterados.
router.post('/api/projects/:project/templates', async function (req, res) {
  const project = safeName(req.params.project);
  if (!project) return fail(res, 400, 'nome de projeto inválido');
  const dir = projectDir(project);
  if (!dir) return fail(res, 404, 'projeto não encontrado: ' + project);

  const templatesRoot = path.join(spx.getStartUpFolder(), 'ASSETS', 'templates');
  const relpath = '/' + String((req.body && req.body.relpath) || '').replace(/\\/g, '/').replace(/^\/+/, '');
  const file = path.join(templatesRoot, relpath);
  if (relpath.includes('..') || !file.startsWith(templatesRoot + path.sep)) return fail(res, 400, 'relpath inválido');
  if (!fs.existsSync(file) || !fs.statSync(file).isFile()) return fail(res, 404, 'template não encontrado: ' + relpath);

  const profileFile = path.join(dir, 'profile.json');
  let profile = (fs.existsSync(profileFile) && spx.GetJsonData(profileFile)) || {};
  const existing = (profile.templates || []).findIndex((template) => template.relpath === relpath);

  try {
    const addTemplateToProfile = require('./routes-application.js').addTemplateToProfile;
    profile = existing >= 0
      ? addTemplateToProfile(profile, relpath.slice(1), project, path.dirname(relpath.slice(1)), String(existing))
      : addTemplateToProfile(profile, file, project, path.dirname(file));
  } catch (error) {
    return fail(res, 422, 'o template não tem uma definição válida (SPXGCTemplateDefinition): ' + error.message);
  }

  await spx.writeFile(profileFile, profile);
  const template = profile.templates.find((entry) => entry.relpath === relpath);
  res.json({ ok: true, action: existing >= 0 ? 'updated' : 'added', project, relpath, description: template ? template.description : '' });
});

module.exports = router;
